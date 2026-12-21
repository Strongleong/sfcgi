#include <errno.h>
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

static int recv_header(int fd, uint8_t data[8]) {
  size_t received = 0;

  while (received < 8) {
    ssize_t n = recv(fd, data + received, 8 - received, 0);

    if (n > 0) {
      received += (size_t)n;
      continue;
    }

    if (n == 0) {
      if (received == 0) {
        return 0;
      }

      errno = ECONNRESET;
      return -1;
    }

    if (errno == EINTR) {
      continue;
    }

    return -1;
  }

  return 1;
}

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

static void inspect_header(SFCGI_Header *header) {
  LOGCIE_INFO(
    "Record: version=%u type=%s (%u) request_id=%u content_length=%u padding_length=%u",
    header->version,
    sfcgi_header_type_label(header->type),
    header->type,
    header->request_id,
    header->content_length,
    header->padding_length
  );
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
    .description = "FastCGI header inspector",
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
    struct sockaddr_in client_addr;
    socklen_t          client_len = sizeof(client_addr);

    int client = accept(server, (struct sockaddr *)&client_addr, &client_len);

    if (client < 0) {
      if (errno == EINTR) {
        continue;
      }

      LOGCIE_ERROR("accept: %s", strerror(errno));
      continue;
    }

    char ip[INET_ADDRSTRLEN] = "?";
    inet_ntop(AF_INET, &client_addr.sin_addr, ip, sizeof(ip));

    LOGCIE_VERBOSE("Client connected: %s:%u", ip, (unsigned)ntohs(client_addr.sin_port));

    uint8_t data[8];
    int     rc = recv_header(client, data);

    if (rc == 1) {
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

      SFCGI_Header header = {0};
      sfcgi_header_decode(data, sizeof(data), &header);

      if (!sfcgi_is_header_correct(&header)) {
        LOGCIE_WARN("Header is not correct");
      }

      inspect_header(&header);

      if (header.type == SFCGI_TYPE_BEGIN_REQUEST) {
        uint8_t encoded[8];
        sfcgi_header_encode(&header, encoded, sizeof(encoded));

        LOGCIE_DEBUG(
          "Respon: %02X %02X %02X %02X %02X %02X %02X %02X",
          encoded[0],
          encoded[1],
          encoded[2],
          encoded[3],
          encoded[4],
          encoded[5],
          encoded[6],
          encoded[7]
        );

        send(client, encoded, 8, 0);
      }

    } else if (rc == 0) {
      LOGCIE_VERBOSE("Client disconnected before sending a header");
    } else {
      LOGCIE_ERROR("Failed to receive header: %s", strerror(errno));
    }

    close(client);
    LOGCIE_VERBOSE("Client disconnected");
  }

  close(server);
  return EXIT_SUCCESS;
}
