#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

// ---

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>

// ---

#define LOGCIE_MODULE "INSPT"
#define LOGCIE_IMPLEMENTATION
#define LOGCIE_DEFAULT_SINK_FORMAT "$([$M:$c$L$r]$)$<13 $m"
#include <logcie.h>

#define OPTLY_IMPLEMENTATION
#define OPTLY_GEN_HELP_FLAG
#define OPTLY_GEN_HELP_COMMAND
#define OPTLY_USAGE_ON_ERROR
#include <optly.h>

#define SFCGI_IMPLEMENTATION
#include <sfcgi.h>

// ---

#define DEFAULT_PORT 9000
#define DEFAULT_BIND "127.0.0.1"
#define BACKLOG      16

static int    create_server(const char *bind_ip, uint16_t port);
static int    accept_client(int server);
static size_t recv_record(int client, uint8_t data[SFCGI_MAX_RECORD_SIZE]);
static void   send_record(int client, const uint8_t *data, size_t size);
static void   close_client(int client);

static void inspect_record(const SFCGI_Record *record) {
  const SFCGI_Header *header = &record->header;
  const char         *type   = "UNKNOWN_TYPE";

  if (header->type >= SFCGI_TYPE_BEGIN_REQUEST && header->type < SFCGI_HeaderType_COUNT) {
    type = sfcgi_header_type_label(header->type);
  }

  LOGCIE_INFO(
    "Record: version=%u type=%s (%u) request_id=%u content_length=%u padding_length=%u",
    header->version,
    type,
    header->type,
    header->request_id,
    header->content_length,
    header->padding_length
  );

  switch (header->type) {
    case SFCGI_TYPE_BEGIN_REQUEST: {
      const SFCGI_Body_BeginRequest *body = &record->body.begin_request;
      LOGCIE_INFO("BEGIN_REQUEST: role=%u flags=0x%02X", (unsigned)body->role, (unsigned)body->flags);
    } break;

    case SFCGI_TYPE_END_REQUEST: {
      const SFCGI_Body_EndRequest *body = &record->body.end_request;
      LOGCIE_INFO("END_REQUEST: app_status=%lu protocol_status=%u", (unsigned long)body->app_status, (unsigned)body->protocol_status);
    } break;

    case SFCGI_TYPE_UNKNOWN_TYPE: {
      LOGCIE_INFO("UNKNOWN_TYPE: type=%u", (unsigned)record->body.unknown_type.type);
    } break;

    default: break;
  }
}

static Logcie_Sink sink = {
  .filter    = {logcie_filter_level_min_fn, (void *)LOGCIE_LEVEL_INFO},
  .formatter = {logcie_token_formatter, "$([$M:$c$L$r]$)$<13 $m"},
  .writer    = {logcie_file_writer, logcie_file_flush, NULL}
};

void setup_logcie(void) {
  sink.writer.data = stdout;
  logcie_remove_all_sinks();
  logcie_add_sink(&sink);
}

int main(int argc, char **argv) {
  setup_logcie();

  OptlyCommand cmd = {
    .name        = NULL,
    .description = "FastCGI record inspector",
    .flags       = optly_flags(
      optly_flag_uint16("port", 'p', "Listening port", .value.as_uint16 = DEFAULT_PORT),
      optly_flag_string("bind", 'b', "IPv4 bind address", .value.as_string = DEFAULT_BIND),
      optly_flag_enum("log-level", .shortname = 'l', .description = "Minimum log level", optly_enum_values("info", "trace", "debug", "verbose", "info", "warn", "error", "fatal"))
    )
  };

  optly_parse_args(argc, argv, &cmd);

  uint16_t    port    = optly_flag_value_uint16(&cmd, "port");
  const char *bind_ip = optly_flag_value_string(&cmd, "bind");

  Logcie_LogLevel level = LOGCIE_LEVEL_INFO;

  for (size_t i = 0; i < sizeof(logcie_level_label) / sizeof(*logcie_level_label); i++) {
    if (strncmp(logcie_level_label[i], optly_flag_value_enum(&cmd, "log-level"), 8) == 0) {
      level = (Logcie_LogLevel)i;
    }
  }

  sink.filter.data = (void *)level;

  if (port == 0) {
    LOGCIE_FATAL("Port cannot be zero");
    return EXIT_FAILURE;
  }

  int server = create_server(bind_ip, port);

  if (server < 0) {
    return EXIT_FAILURE;
  }

  for (;;) {
    int client = accept_client(server);

    if (client < 0) {
      continue;
    }

    uint8_t      data[SFCGI_MAX_RECORD_SIZE];
    size_t       size = recv_record(client, data);
    SFCGI_Record request;

    LOGCIE_DEBUG(
      "Header: %02X %02X %02X %02X %02X %02X %02X %02X",
      data[0],
      data[1],
      data[2],
      data[3],
      data[4],
      data[5],
      data[6],
      data[7]
    );

    LOGCIE_DEBUG(
      "Body:   %02X %02X %02X %02X %02X %02X %02X %02X",
      data[8 + 0],
      data[8 + 1],
      data[8 + 2],
      data[8 + 3],
      data[8 + 4],
      data[8 + 5],
      data[8 + 6],
      data[8 + 7]
    );

    if (size > 0 && sfcgi_record_decode(data, size, &request) != 0) {
      if (!sfcgi_is_header_correct(&request.header)) {
        LOGCIE_WARN("Header is not correct");
      }

      inspect_record(&request);

      switch (request.header.type) {
        case SFCGI_TYPE_BEGIN_REQUEST: {
          size = sfcgi_record_encode(&request, data, sizeof(data));
          send_record(client, data, size);
          break;
        }

        default: {
          SFCGI_Record response = sfcgi_unknown_type(request.header.type);
          size                  = sfcgi_record_encode(&response, data, sizeof(data));
          LOGCIE_INFO("-------------------------");
          inspect_record(&response);
          send_record(client, data, size);
          break;
        }
      }
    }

    close_client(client);
  }
}

// --- Sockets ---

static int create_server(const char *bind_ip, uint16_t port) {
  int server = socket(AF_INET, SOCK_STREAM, 0);

  if (server < 0) {
    LOGCIE_FATAL("socket: %s", strerror(errno));
    return -1;
  }

  int reuse = 1;

  if (setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) < 0) {
    LOGCIE_FATAL("setsockopt: %s", strerror(errno));
    close(server);
    return -1;
  }

  struct sockaddr_in addr = {0};
  addr.sin_family         = AF_INET;
  addr.sin_port           = htons(port);

  if (inet_pton(AF_INET, bind_ip, &addr.sin_addr) != 1) {
    LOGCIE_FATAL("Invalid bind address: %s", bind_ip);
    close(server);
    return -1;
  }

  if (bind(server, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
    LOGCIE_FATAL("bind: %s", strerror(errno));
    close(server);
    return -1;
  }

  if (listen(server, BACKLOG) < 0) {
    LOGCIE_FATAL("listen: %s", strerror(errno));
    close(server);
    return -1;
  }

  LOGCIE_INFO("Listening on %s:%u", bind_ip, (unsigned)port);

  return server;
}

static int accept_client(int server) {
  struct sockaddr_in client_addr;
  socklen_t          client_len = sizeof(client_addr);

  int client = accept(server, (struct sockaddr *)&client_addr, &client_len);

  if (client < 0) {
    if (errno != EINTR) {
      LOGCIE_ERROR("accept: %s", strerror(errno));
    }

    return -1;
  }

  char ip[INET_ADDRSTRLEN] = "?";
  inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));

  LOGCIE_VERBOSE("Client connected: %s:%u", ip, (unsigned)ntohs(client_addr.sin_port));

  return client;
}

static size_t recv_record(int client, uint8_t data[SFCGI_MAX_RECORD_SIZE]) {
  size_t received = 0;
  size_t size     = SFCGI_HEADER_SIZE;

  while (received < size) {
    ssize_t n = recv(client, data + received, size - received, 0);

    if (n > 0) {
      received += (size_t)n;

      if (received == SFCGI_HEADER_SIZE) {
        size = sfcgi_peek_record_size(data, received);
      }

      continue;
    }

    if (n == 0) {
      if (received == 0) {
        LOGCIE_VERBOSE("Client disconnected before sending a record");
        return 0;
      }

      errno = ECONNRESET;
    } else if (errno == EINTR) {
      continue;
    }

    LOGCIE_ERROR("Failed to receive record: %s", strerror(errno));
    return 0;
  }

  return size;
}

static void send_record(int client, const uint8_t *data, size_t size) {
  size_t sent = 0;

  while (sent < size) {
    ssize_t n = send(client, data + sent, size - sent, MSG_NOSIGNAL);

    if (n > 0) {
      sent += (size_t)n;
      continue;
    }

    if (n < 0 && errno == EINTR) {
      continue;
    }

    if (n == 0) {
      errno = EPIPE;
    }

    LOGCIE_ERROR("Failed to send record: %s", strerror(errno));
    return;
  }
}

static void close_client(int client) {
  close(client);
  LOGCIE_VERBOSE("Client disconnected");
}
