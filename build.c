#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// ---

#ifdef _WIN32
#include <direct.h>
#include <io.h>
#include <process.h>
#include <windows.h>

// ERROR from windows clashes with logging macros in optly
#ifdef ERROR
#undef ERROR
#endif

#define mkdir(path, mode) _mkdir(path)
#define PATH_SEP          "\\"
#define PATH_LIST_SEP     ';'
#else
#include <dirent.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#define PATH_SEP      "/"
#define PATH_LIST_SEP ':'
#endif

// ---

#define ARR_LEN(array) ((int)sizeof(array) / (int)sizeof((array)[0]))

#define LOGCIE_MODULE "build"
#define LOGCIE_IMPLEMENTATION
#include "./libs/logcie.h"

#define OPTLY_GEN_HELP_FLAG
#define OPTLY_GEN_HELP_COMMAND
#define OPTLY_IMPLEMENTATION
#include "./libs/optly.h"

// ---

#define PATH_MAX_LEN        4096
#define CMD_MAX_ARGV        128
#define CMD_MAX_LINE        1024
#define MAX_EXAMPLES        64
#define MAX_BUILD_FLAGS     16
#define MAX_EXAMPLE_SOURCES (CMD_MAX_ARGV - 32)

#define DEFAULT_NGINX_PORT 8080

#define NGINX_PID_PATH    "." PATH_SEP "nginx" PATH_SEP "nginx.pid"
#define NGINX_LISTEN_PATH "." PATH_SEP "nginx" PATH_SEP "listen.conf"

// NOTE: strum is the reference .tspec runner, but the format is not tied to
// it. --tspec-runner exists so a second implementation can be dropped in
// without touching this file.
#define DEFAULT_TSPEC_RUNNER "strum"
#define STRUM_HOMEPAGE       "https://github.com/Strongleong/Strum"

static OptlyCommand command = {
  "build",
  NULL,
  .flags = optly_flags(
    optly_flag_bool("debug", 'd', "Compile with debug flags"),
    optly_flag_bool("silent", 's', "Compile without unnecessary output"),
    optly_flag_bool("verbose", 'v', "Show more info while compiling, override --silent"),
    optly_flag_string("outdir", 'o', "Set output dir", .value.as_string = "." PATH_SEP "out" PATH_SEP),
    optly_flag_string("c-compiler", 'c', "Set which C compiler to use", .value.as_string = "clang"),
    optly_flag_string("cpp-compiler", 'x', "Set which C++ compiler to use", .value.as_string = "clang++"),
    optly_flag_bool("dry-run", 'r', "Do not compile but show compile commands"),
    optly_flag_bool("thread-sanitizer", 'T', "Compile with thread sanitizer instead of address sanitizer")
  ),
  .commands = optly_commands(
    optly_command(
      "tests",
      "Run the .tspec test suite",
      .flags = optly_flags(
        optly_flag_string("tspec-runner", 't', "Executable used to run .tspec files", .value.as_string = DEFAULT_TSPEC_RUNNER)
      ),
      .positionals = optly_positionals(
        optly_positional("target", "Passed through to the runner", .min = 0, .max = 0)
      )
    ),
    optly_command(
      "nginx",
      "Start nginx, reload or stop it if needed",
      .flags = optly_flags(
        optly_flag_uint16("port", 'p', "Port that nginx will listen on", .value.as_uint16 = DEFAULT_NGINX_PORT),
        optly_flag_bool("check", 'c', "Check if nginx is running or not"),
        optly_flag_bool("force", 'f', "Reload nginx if it is already running"),
        optly_flag_bool("stop", 's', "Stop nginx")
      )
    )
  ),
};

static Logcie_LogLevel stdout_sink_log_level = LOGCIE_LEVEL_INFO;

static uint8_t stdout_sink_filter(const void *data, Logcie_Log *log) {
  (void)data;

  if (!log->module || strcmp(log->module, "build") != 0) {
    return false;
  }

  return logcie_filter_level_min_fn((void *)stdout_sink_log_level, log);
}

static Logcie_Sink stdout_sink = {
  .formatter = {logcie_token_formatter, LOGCIE_COLOR_GRAY "[$M]$r $c$L$r: $m"},
  .writer    = {logcie_file_writer, logcie_file_flush, NULL},
  .filter    = {stdout_sink_filter, NULL}
};

static Logcie_Sink optly_sink = {
  .formatter = {logcie_token_formatter, LOGCIE_COLOR_GRAY "[$M]$r $c$L$r:$m"},
  .writer    = {logcie_file_writer, logcie_file_flush, NULL},
  .filter    = logcie_filter_and(
    logcie_filter_module_eq("optly"),
    logcie_filter_level_min(LOGCIE_LEVEL_INFO)
  )
};

static void setup_logcie(void) {
  stdout_sink.writer.data = stdout;
  optly_sink.writer.data  = stdout;

  // NOTE: the built-in sink is an ordinary sink and stays registered unless it
  // is removed. Leaving it in would print every line twice, once in its own
  // format and once in ours.
  logcie_remove_sink(logcie_get_default_sink());

  logcie_add_sink(&stdout_sink);
  logcie_add_sink(&optly_sink);

  LOGCIE_INFO("Build system started...");
}

typedef struct {
  char  path[PATH_MAX_LEN];
  char *name;
} WalkEntry;

static bool walk_dir(const char *dir, bool (*cb)(const WalkEntry *entry, void *user), void *user) {
#ifdef _WIN32
  WIN32_FIND_DATAA fd;
  char             search[PATH_MAX_LEN];

  int len = snprintf(search, sizeof(search), "%s%s*", dir, PATH_SEP);

  if (len < 0 || (size_t)len >= sizeof(search)) {
    LOGCIE_ERROR("Directory path is too long: %s", dir);
    return false;
  }

  HANDLE hFind = FindFirstFileA(search, &fd);

  if (hFind == INVALID_HANDLE_VALUE) {
    return false;
  }

  bool result = true;

  do {
    if (strcmp(fd.cFileName, ".") == 0 || strcmp(fd.cFileName, "..") == 0) {
      continue;
    }

    WalkEntry entry;

    len = snprintf(entry.path, sizeof(entry.path), "%s%s%s", dir, PATH_SEP, fd.cFileName);

    if (len < 0 || (size_t)len >= sizeof(entry.path)) {
      LOGCIE_ERROR("Path is too long: %s%s%s", dir, PATH_SEP, fd.cFileName);
      result = false;
      break;
    }

    entry.name = entry.path + strlen(dir) + 1;

    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (!walk_dir(entry.path, cb, user)) {
        result = false;
        break;
      }

      continue;
    }

    if (!cb(&entry, user)) {
      result = false;
      break;
    }
  } while (FindNextFileA(hFind, &fd));

  if (!result) {
    FindClose(hFind);
    return false;
  }

  DWORD error = GetLastError();
  FindClose(hFind);

  if (error != ERROR_NO_MORE_FILES) {
    LOGCIE_ERROR("Failed to enumerate directory %s (error %lu)", dir, error);
    return false;
  }

  return true;
#else
  DIR *d = opendir(dir);

  if (!d) {
    LOGCIE_ERROR("Could not open directory %s: %s", dir, strerror(errno));
    return false;
  }

  struct dirent *e;

  while ((e = readdir(d)) != NULL) {
    if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) {
      continue;
    }

    WalkEntry entry;

    int len = snprintf(entry.path, sizeof(entry.path), "%s%s%s", dir, PATH_SEP, e->d_name);

    if (len < 0 || (size_t)len >= sizeof(entry.path)) {
      LOGCIE_ERROR("Path is too long: %s%s%s", dir, PATH_SEP, e->d_name);
      closedir(d);
      return false;
    }

    entry.name = entry.path + strlen(dir) + 1;

    struct stat st;

    if (stat(entry.path, &st) == -1) {
      continue;
    }

    // NOTE: a directory is descended into and never also handed to the
    // callback. Doing both would try to compile a directory named foo.c.
    if (S_ISDIR(st.st_mode)) {
      if (!walk_dir(entry.path, cb, user)) {
        closedir(d);
        return false;
      }

      continue;
    }

    if (!cb(&entry, user)) {
      closedir(d);
      return false;
    }
  }

  closedir(d);
  return true;
#endif
}

#define UNUSED(value) (void)(value)
#define TODO(message)                                                  \
  do {                                                                 \
    fprintf(stderr, "%s:%d: TODO: %s\n", __FILE__, __LINE__, message); \
    abort();                                                           \
  } while (0)

#define UNREACHABLE(message)                                                  \
  do {                                                                        \
    fprintf(stderr, "%s:%d: UNREACHABLE: %s\n", __FILE__, __LINE__, message); \
    abort();                                                                  \
  } while (0)

static intptr_t start_process(char *const argv[]) {
#ifdef _WIN32
  intptr_t result = _spawnvp(_P_NOWAIT, argv[0], (const char *const *)argv);

  if (result == -1) {
    LOGCIE_ERROR("Failed to spawn process %s: %s", argv[0], strerror(errno));
  }

  return result;
#else
  pid_t cpid = fork();

  if (cpid < 0) {
    LOGCIE_ERROR("Could not fork child process: %s", strerror(errno));
    return -1;
  }

  if (cpid > 0) {
    return (intptr_t)cpid;
  }

  execvp(argv[0], argv);

  fprintf(stderr, "Could not exec child process for %s: %s\n", argv[0], strerror(errno));
  fflush(stderr);
  _exit(127);
#endif
}

static bool wait_cmd(intptr_t pid) {
  if (pid == -1) {
    return false;
  }

#ifdef _WIN32
  HANDLE process = (HANDLE)pid;
  DWORD  result  = WaitForSingleObject(process, INFINITE);

  if (result != WAIT_OBJECT_0) {
    LOGCIE_ERROR("Could not wait on child process (error: %lu)", GetLastError());
    CloseHandle(process);
    return false;
  }

  DWORD exit_status;

  if (!GetExitCodeProcess(process, &exit_status)) {
    LOGCIE_ERROR("Could not get process exit code (error: %lu)", GetLastError());
    CloseHandle(process);
    return false;
  }

  CloseHandle(process);

  if (exit_status != 0) {
    LOGCIE_ERROR("Command exited with exit code %lu", exit_status);
    return false;
  }
#else
  int   wstatus = 0;
  pid_t result;

  do {
    result = waitpid((pid_t)pid, &wstatus, 0);
  } while (result < 0 && errno == EINTR);

  if (result < 0) {
    LOGCIE_ERROR("Could not wait on command (pid: %ld): %s", (long)pid, strerror(errno));
    return false;
  }

  if (WIFEXITED(wstatus)) {
    int exit_code = WEXITSTATUS(wstatus);

    if (exit_code != 0) {
      LOGCIE_ERROR("Command exited with exit code %d", exit_code);
      return false;
    }
  } else if (WIFSIGNALED(wstatus)) {
    LOGCIE_ERROR("Command process was terminated by signal %d", WTERMSIG(wstatus));
    return false;
  } else {
    LOGCIE_ERROR("Command ended with an unexpected process status");
    return false;
  }
#endif

  return true;
}

static bool run_cmd(char *const argv[]) {
  // NOTE: the child shares this stdout. Without a flush its output can
  // overtake anything buffered here but not yet written.
  fflush(stdout);
  fflush(stderr);

  return wait_cmd(start_process(argv));
}

static int fs_exists(const char *path) {
#ifdef _WIN32
  return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return stat(path, &st) == 0;
#endif
}

static int fs_is_dir(const char *path) {
#ifdef _WIN32
  DWORD attr = GetFileAttributesA(path);
  return attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static size_t cmd_to_string(char *const *cmd, char *str, size_t cap) {
  if (cmd == NULL || str == NULL || cap == 0) {
    return 0;
  }

  size_t len = 0;
  str[0]     = '\0';

  for (char *const *c = cmd; *c; c++) {
    int written = snprintf(str + len, cap - len, "%s ", *c);

    if (written < 0) {
      break;
    }

    if ((size_t)written >= cap - len) {
      len = cap - 1;
      break;
    }

    len += (size_t)written;
  }

  return len;
}

static size_t log_cmd(char *const *cmd) {
  char   line[CMD_MAX_LINE] = {0};
  size_t res                = cmd_to_string(cmd, line, sizeof(line));

  LOGCIE_INFO("+%s", line);

  return res;
}

static bool is_executable(const char *path) {
#ifdef _WIN32
  return _access(path, 0) == 0;
#else
  return access(path, X_OK) == 0;
#endif
}

// NOTE: a name containing a separator is taken as written, a bare name is
// looked up on PATH. That is the rule execvp already follows.
static bool find_executable(const char *name, char *out, size_t out_cap) {
  if (name == NULL || out == NULL || out_cap == 0) {
    return false;
  }

#ifdef _WIN32
  bool has_separator = strchr(name, '/') != NULL || strchr(name, '\\') != NULL;
#else
  bool has_separator = strchr(name, '/') != NULL;
#endif

  if (has_separator) {
    int len = snprintf(out, out_cap, "%s", name);
    return len >= 0 && (size_t)len < out_cap && is_executable(out);
  }

  const char *path = getenv("PATH");

  if (!path) {
    return false;
  }

  while (true) {
    const char *sep = strchr(path, PATH_LIST_SEP);
    size_t      len = sep ? (size_t)(sep - path) : strlen(path);

    int written;

    if (len == 0) {
      written = snprintf(out, out_cap, "." PATH_SEP "%s", name);
    } else {
      written = snprintf(out, out_cap, "%.*s" PATH_SEP "%s", (int)len, path, name);
    }

    if (written >= 0 && (size_t)written < out_cap && is_executable(out)) {
      return true;
    }

    if (!sep) {
      break;
    }

    path = sep + 1;
  }

  return false;
}

static bool run_tests(OptlyCommand *tests) {
  const char *runner = optly_flag_value_string(tests, "tspec-runner");
  char        resolved[PATH_MAX_LEN];

  if (!find_executable(runner, resolved, sizeof(resolved))) {
    LOGCIE_FATAL("Could not find a .tspec runner named '%s'", runner);

    if (strcmp(runner, DEFAULT_TSPEC_RUNNER) == 0) {
      LOGCIE_INFO("strum is the reference runner: " STRUM_HOMEPAGE);
      LOGCIE_INFO("Build it and put it on PATH, or point --tspec-runner at the binary");
    } else {
      LOGCIE_INFO("Check the path, or drop --tspec-runner to use " DEFAULT_TSPEC_RUNNER);
    }

    return false;
  }

  LOGCIE_VERBOSE("Using tspec runner %s", resolved);

  char *cmd[CMD_MAX_ARGV] = {0};
  int   i                 = 0;

  cmd[i++] = resolved;

  // NOTE: anything positional goes straight to the runner, so
  // `./build tests tests/filters` narrows a run without this file needing to
  // know what a target is.
  OptlyPositional *targets = optly_get_positional(tests, "target");

  if (targets) {
    for (size_t t = 0; t < targets->count; t++) {
      if (i >= CMD_MAX_ARGV - 1) {
        LOGCIE_ERROR("Too many test targets");
        return false;
      }

      cmd[i++] = targets->values[t];
    }
  }

  cmd[i] = NULL;
  log_cmd(cmd);

  if (optly_flag_value_bool(&command, "dry-run")) {
    return true;
  }

  return run_cmd(cmd);
}

static int configure_nginx(uint16_t port) {
  FILE *file = fopen(NGINX_LISTEN_PATH, "w");

  if (file == NULL) {
    LOGCIE_ERROR("Failed to open %s: %s", NGINX_LISTEN_PATH, strerror(errno));
    return -1;
  }

  if (fprintf(file, "listen %u;\n", (unsigned)port) < 0) {
    LOGCIE_ERROR("Failed to write %s: %s", NGINX_LISTEN_PATH, strerror(errno));
    fclose(file);
    return -1;
  }

  if (fclose(file) == EOF) {
    LOGCIE_ERROR("Failed to close %s: %s", NGINX_LISTEN_PATH, strerror(errno));
    return -1;
  }

  LOGCIE_DEBUG("Configured nginx listening port: %u", (unsigned)port);

  return 0;
}

static bool read_nginx_pid(long *pid) {
  FILE *file = fopen(NGINX_PID_PATH, "r");

  if (file == NULL) {
    return false;
  }

  char line[64];

  if (fgets(line, sizeof(line), file) == NULL) {
    fclose(file);
    return false;
  }

  fclose(file);

  errno       = 0;
  char *end   = NULL;
  long  value = strtol(line, &end, 10);

  if (errno == ERANGE || end == line || value <= 1 || value > INT_MAX) {
    return false;
  }

  while (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n') {
    end++;
  }

  if (*end != '\0') {
    return false;
  }

  *pid = value;
  return true;
}

static bool nginx_is_running(void) {
  long pid;

  if (!read_nginx_pid(&pid)) {
    return false;
  }

#ifdef _WIN32
  HANDLE process = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)pid);

  if (process == NULL) {
    return GetLastError() == ERROR_ACCESS_DENIED;
  }

  DWORD result = WaitForSingleObject(process, 0);
  CloseHandle(process);

  return result == WAIT_TIMEOUT;
#else
  if (kill((pid_t)pid, 0) == 0) {
    return true;
  }

  return errno == EPERM;
#endif
}

static int signal_nginx(char *cmd[], const char *action) {
#ifdef _WIN32
  int i = 5;

  cmd[i++] = "-s";
  cmd[i++] = (char *)action;
  cmd[i]   = NULL;

  log_cmd(cmd);
  return run_cmd(cmd) ? 0 : 1;
#else
  (void)cmd;
  long pid;

  if (!read_nginx_pid(&pid)) {
    LOGCIE_ERROR("Could not read a valid nginx PID from %s", NGINX_PID_PATH);
    return 1;
  }

  int sig;

  if (strcmp(action, "stop") == 0) {
    sig = SIGTERM;
  } else if (strcmp(action, "reload") == 0) {
    sig = SIGHUP;
  } else {
    LOGCIE_ERROR("Unknown nginx signal action: %s", action);
    return 1;
  }

  if (kill((pid_t)pid, sig) < 0) {
    LOGCIE_ERROR("Failed to signal nginx (pid: %ld): %s", pid, strerror(errno));
    return 1;
  }

  LOGCIE_DEBUG("Sent %s signal to nginx (pid: %ld)", action, pid);

  return 0;
#endif
}

static int run_nginx(const OptlyCommand *const nginx) {
  bool is_force = optly_flag_value_bool(nginx, "force");
  bool is_stop  = optly_flag_value_bool(nginx, "stop");
  bool is_check = optly_flag_value_bool(nginx, "check");
  bool dry_run  = optly_flag_value_bool(&command, "dry-run");

  bool is_running = nginx_is_running();

  // NOTE: common nginx arguments are defined only once. Signal-specific
  // arguments are appended when required.
  char *cmd[CMD_MAX_ARGV] = {
    "nginx",
    "-p",
    "nginx",
    "-c",
    "nginx.conf",
    NULL,
  };

  if (is_stop) {
    if (!is_running) {
      LOGCIE_WARN("Nginx is not running");
      return 0;
    }

    if (dry_run) {
      LOGCIE_INFO("Would stop nginx");
      return 0;
    }

    LOGCIE_INFO("Stopping nginx");
    return signal_nginx(cmd, "stop");
  }

  if (is_check) {
    LOGCIE_INFO("Nginx is currently %srunning", is_running ? "" : "NOT");
    return 0;
  }

  if (is_running && !is_force) {
    LOGCIE_WARN("Nginx is already running (use --force to reload)");
    return 1;
  }

  uint16_t port = optly_flag_value_uint16(nginx, "port");

  if (port == 0) {
    LOGCIE_FATAL("Nginx port cannot be zero");
    return 1;
  }

  if (dry_run) {
    LOGCIE_INFO("Would configure nginx to listen on port %u", (unsigned)port);

    if (is_running) {
      LOGCIE_INFO("Would reload nginx");
    } else {
      log_cmd(cmd);
    }

    return 0;
  }

  if (configure_nginx(port) < 0) {
    return 1;
  }

  if (is_running) {
    LOGCIE_INFO("Reloading nginx");

    if (signal_nginx(cmd, "reload") != 0) {
      return 1;
    }
  } else {
    LOGCIE_INFO("Starting nginx");
    log_cmd(cmd);

    if (!run_cmd(cmd)) {
      return 1;
    }
  }

  LOGCIE_INFO("Nginx is listening on http://localhost:%u", (unsigned)port);
  return 0;
}

static char outdir[PATH_MAX_LEN] = {0};

static int read_build_flags(const char *path, char *storage, size_t cap, char **out, int max) {
  FILE *f = fopen(path, "r");

  if (!f) {
    return errno == ENOENT ? 0 : -1;
  }

  size_t len = fread(storage, 1, cap - 1, f);
  fclose(f);

  if (len == cap - 1) {
    LOGCIE_ERROR("Build flags file is too large: %s", path);
    return -1;
  }

  storage[len] = '\0';

  int   count = 0;
  char *token = strtok(storage, " \t\r\n");

  while (token) {
    if (count >= max) {
      LOGCIE_ERROR("Too many build flags in %s", path);
      return -1;
    }

    out[count++] = token;
    token        = strtok(NULL, " \t\r\n");
  }

  return count;
}

static bool build_self(void) {
  LOGCIE_VERBOSE("Building self");

  char *cmd[11] = {0};
  int   i       = 0;

  cmd[i++] = optly_flag_value_string(&command, "c-compiler");
  cmd[i++] = "-Wall";
  cmd[i++] = "-Wextra";
  cmd[i++] = "-O3";
  cmd[i++] = "-I.";
  cmd[i++] = "-I./libs";
  cmd[i++] = "./build.c";
  cmd[i++] = "-o";
  cmd[i++] = "./build";
  cmd[i++] = NULL;

  log_cmd(cmd);
  return run_cmd(cmd);
}

static bool build_example(const char *source, const char *name) {
  char out[PATH_MAX_LEN];
  int  len = snprintf(out, sizeof(out), "%s%s", outdir, name);

  if (len < 0 || (size_t)len >= sizeof(out)) {
    LOGCIE_ERROR("Output path is too long: %s", name);
    return false;
  }

  char *ext = strrchr(source, '.');

  if (!ext) {
    return true;
  }

  bool cpp = strcmp(ext, ".cpp") == 0;

  if (!cpp && strcmp(ext, ".c") != 0) {
    return true;
  }

  LOGCIE_VERBOSE("Building example %s", name);

  char *cmd[CMD_MAX_ARGV] = {0};
  int   i                 = 0;

  cmd[i++] = cpp ? optly_flag_value_string(&command, "cpp-compiler")
                 : optly_flag_value_string(&command, "c-compiler");
  cmd[i++] = "-Wall";
  cmd[i++] = "-Wextra";
  cmd[i++] = cpp ? "-std=c++11" : "-std=c99";

  if (optly_flag_value_bool(&command, "debug")) {
    cmd[i++] = "-ggdb";
#ifndef _WIN32
    cmd[i++] = optly_flag_value_bool(&command, "thread-sanitizer") ? "-fsanitize=thread" : "-fsanitize=address";
#endif
    cmd[i++] = "-fno-omit-frame-pointer";
    cmd[i++] = "-DLOGCIE_DEBUG_CHECKS";
    cmd[i++] = "-Og";
  } else {
    cmd[i++] = "-O3";
  }

  cmd[i++] = "-I.";
  cmd[i++] = "-I./libs";
  cmd[i++] = (char *)source;
  cmd[i++] = "-o";
  cmd[i++] = out;

  char flags_path[PATH_MAX_LEN];
  len = snprintf(flags_path, sizeof(flags_path), "%.*s.flags", (int)(ext - source), source);

  if (len < 0 || (size_t)len >= sizeof(flags_path)) {
    LOGCIE_ERROR("Build flags path is too long: %s", source);
    return false;
  }

  char  flag_storage[PATH_MAX_LEN];
  char *flags[MAX_BUILD_FLAGS];

  int flag_count = read_build_flags(flags_path, flag_storage, sizeof(flag_storage), flags, MAX_BUILD_FLAGS);

  if (flag_count < 0) {
    return false;
  }

  if (i + flag_count >= CMD_MAX_ARGV) {
    LOGCIE_ERROR("Too many compiler arguments for example %s", name);
    return false;
  }

  for (int f = 0; f < flag_count; f++) {
    cmd[i++] = flags[f];
  }

  cmd[i++] = NULL;

  log_cmd(cmd);

  return optly_flag_value_bool(&command, "dry-run") || run_cmd(cmd);
}

typedef struct {
  bool all;
} BuildExamples;

static bool build_example_entry(const WalkEntry *entry, void *user) {
  BuildExamples *state = (BuildExamples *)user;
  char          *ext   = strrchr(entry->name, '.');

  if (!ext || (strcmp(ext, ".c") != 0 && strcmp(ext, ".cpp") != 0)) {
    return true;
  }

  char name[PATH_MAX_LEN];
  size_t len = (size_t)(ext - entry->name);

  if (len == 0 || len >= sizeof(name)) {
    LOGCIE_ERROR("Invalid example name: %s", entry->name);
    state->all = false;
    return true;
  }

  memcpy(name, entry->name, len);
  name[len] = '\0';

  if (!build_example(entry->path, name)) {
    state->all = false;
  }

  return true;
}

static bool build_examples(void) {
  const char *root = "." PATH_SEP "examples";

  BuildExamples state = {
    .all = true,
  };

  if (!walk_dir(root, build_example_entry, &state)) {
    return false;
  }

  return state.all;
}

int main(int argc, char *argv[]) {
  setup_logcie();
  optly_parse_args(argc, argv, &command);

  if (optly_flag_value_bool(&command, "silent")) {
    stdout_sink_log_level = LOGCIE_LEVEL_WARN;
  }

  if (optly_flag_value_bool(&command, "verbose")) {
    stdout_sink_log_level = LOGCIE_LEVEL_VERBOSE;
  }

  bool dry_run = optly_flag_value_bool(&command, "dry-run");

  if (!dry_run && !build_self()) {
    LOGCIE_FATAL("Failed to rebuild build tool");
    return 1;
  }

  if (optly_is_command(command.next_command, "tests")) {
    return run_tests(command.next_command) ? 0 : 1;
  }

  if (optly_is_command(command.next_command, "nginx")) {
    return run_nginx(command.next_command) == 0 ? 0 : 1;
  }

  int len = snprintf(outdir, sizeof(outdir), "%s", optly_flag_value_string(&command, "outdir"));

  if (len < 0 || (size_t)len >= sizeof(outdir)) {
    LOGCIE_FATAL("Output directory path is too long");
    return 1;
  }

  size_t outdir_len = strlen(outdir);

  if (outdir_len == 0) {
    LOGCIE_FATAL("Output directory cannot be empty");
    return 1;
  }

  if (outdir[outdir_len - 1] != PATH_SEP[0]) {
    if (outdir_len + 1 >= sizeof(outdir)) {
      LOGCIE_FATAL("Output directory path is too long");
      return 1;
    }

    outdir[outdir_len++] = PATH_SEP[0];
    outdir[outdir_len]   = '\0';
  }

  if (!fs_is_dir(outdir)) {
    if (fs_exists(outdir)) {
      LOGCIE_FATAL("Output path exists but is not a directory: %s", outdir);
      return 1;
    }

    if (dry_run) {
      LOGCIE_INFO("Would create output directory %s", outdir);
    } else {
      LOGCIE_WARN("Output directory does not exist. Creating...");

      if (mkdir(outdir, 0755) == -1 && !fs_is_dir(outdir)) {
        LOGCIE_FATAL("Cannot create output directory %s: %s", outdir, strerror(errno));
        return 1;
      }
    }
  }

  return build_examples() ? 0 : 1;
}
