/*
The MIT License (MIT)
Copyright (c) 2026 Nikita Chulkov nikita_chul@mail.ru
Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

#ifndef SFCGI_H
#define SFCGI_H

#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifndef SFCGI_DEF
#define SFCGI_DEF extern
#endif

#define SFCGI_VERSION_MAJOR   0
#define SFCGI_VERSION_MINOR   0
#define SFCGI_VERSION_RELEASE 1
#define SFCGI_VERSION_NUMBER                                     \
  (SFCGI_VERSION_MAJOR * 100 * 100 + SFCGI_VERSION_MINOR * 100 + \
   SFCGI_VERSION_RELEASE)

#define SFCGI_VERSION_FULL \
  SFCGI_VERSION_MAJOR.SFCGI_VERSION_MINOR.SFCGI_VERSION_RELEASE
#define SFCGI_QUOTE(str)            #str
#define SFCGI_EXPAND_AND_QUOTE(str) SFCGI_QUOTE(str)
#define SFCGI_VERSION_STRING        SFCGI_EXPAND_AND_QUOTE(SFCGI_VERSION_FULL)

#ifndef SFCGI_LOG
#ifdef LOGCIE
#ifdef LOGCIE_VA_LOGS
#define SFCGI_LOG(level, msg, ...) LOGCIE_LOG_MOD_VA("SFCGI", level, msg, __VA_ARGS__)
#else
#define SFCGI_LOG(level, ...) LOGCIE_LOG_MOD("SFCGI", level, __VA_ARGS__)
#endif
#else
#define SFCGI_LOG(level, ...) ((void)0)
#endif
#endif

#define SFCGI_HEADER_SIZE        8
#define SFCGI_BEGIN_REQUEST_SIZE 8
#define SFCGI_END_REQUEST_SIZE   8
#define SFCGI_UNKNOWN_TYPE_SIZE  8
#define SFCGI_MAX_CONTENT_SIZE   UINT16_MAX
#define SFCGI_MAX_RECORD_SIZE    (8UL + UINT16_MAX + UINT8_MAX)

#ifdef __cplusplus
extern "C" {
#endif

// NOTE: WIRE_MAX preserves unknown values in C++ and with -fshort-enums.
typedef enum SFCGI_HeaderType {
  SFCGI_TYPE_BEGIN_REQUEST = 1,
  SFCGI_TYPE_ABORT_REQUEST,
  SFCGI_TYPE_END_REQUEST,
  SFCGI_TYPE_PARAMS,
  SFCGI_TYPE_STDIN,
  SFCGI_TYPE_STDOUT,
  SFCGI_TYPE_STDERR,
  SFCGI_TYPE_DATA,
  SFCGI_TYPE_GET_VALUES,
  SFCGI_TYPE_GET_VALUES_RESULT,
  SFCGI_TYPE_UNKNOWN_TYPE,
  SFCGI_HeaderType_COUNT,
  SFCGI_HeaderType_WIRE_MAX = UINT8_MAX,
} SFCGI_HeaderType;

static inline const char *sfcgi_header_type_label(SFCGI_HeaderType type) {
  assert(SFCGI_HeaderType_COUNT == 12 && "New FCGI header type is not handled in sfcgi_header_type_label");

  switch (type) {
    case SFCGI_TYPE_BEGIN_REQUEST:     return "SFCGI_TYPE_BEGIN_REQUEST";
    case SFCGI_TYPE_ABORT_REQUEST:     return "SFCGI_TYPE_ABORT_REQUEST";
    case SFCGI_TYPE_END_REQUEST:       return "SFCGI_TYPE_END_REQUEST";
    case SFCGI_TYPE_PARAMS:            return "SFCGI_TYPE_PARAMS";
    case SFCGI_TYPE_STDIN:             return "SFCGI_TYPE_STDIN";
    case SFCGI_TYPE_STDOUT:            return "SFCGI_TYPE_STDOUT";
    case SFCGI_TYPE_STDERR:            return "SFCGI_TYPE_STDERR";
    case SFCGI_TYPE_DATA:              return "SFCGI_TYPE_DATA";
    case SFCGI_TYPE_GET_VALUES:        return "SFCGI_TYPE_GET_VALUES";
    case SFCGI_TYPE_GET_VALUES_RESULT: return "SFCGI_TYPE_GET_VALUES_RESULT";
    case SFCGI_TYPE_UNKNOWN_TYPE:      return "SFCGI_TYPE_UNKNOWN_TYPE";
    default:                           break;
  }

  assert(false && "Unreachable sfcgi_header_type_label");
  return "UNKNOWN_TYPE";
}

typedef enum SFCGI_Role {
  SFCGI_ROLE_RESPONDER = 1,
  SFCGI_ROLE_AUTHORIZER,
  SFCGI_ROLE_FILTER,
  SFCGI_Role_COUNT,
  SFCGI_Role_WIRE_MAX = UINT16_MAX,
} SFCGI_Role;

static inline const char *sfcgi_role_label(SFCGI_Role role) {
  assert(SFCGI_Role_COUNT == 4 && "New FCGI role is not handled in sfcgi_role_label");

  switch (role) {
    case SFCGI_ROLE_RESPONDER:  return "SFCGI_ROLE_RESPONDER";
    case SFCGI_ROLE_AUTHORIZER: return "SFCGI_ROLE_AUTHORIZER";
    case SFCGI_ROLE_FILTER:     return "SFCGI_ROLE_FILTER";
    default:                    break;
  }

  assert(false && "Unreachable sfcgi_role_label");
  return "UNKNOWN_ROLE";
}

typedef enum SFCGI_ProtocolStatus {
  SFCGI_STATUS_REQUEST_COMPLETE = 0,
  SFCGI_STATUS_CANT_MPX_CONN,
  SFCGI_STATUS_OVERLOADED,
  SFCGI_STATUS_UNKNOWN_ROLE,
  SFCGI_ProtocolStatus_COUNT,
  SFCGI_ProtocolStatus_WIRE_MAX = UINT8_MAX,
} SFCGI_ProtoStatus;

static inline const char *sfcgi_protocol_status_label(SFCGI_ProtoStatus status) {
  assert(SFCGI_ProtocolStatus_COUNT == 4 && "New FCGI protocol status is not handled in sfcgi_protocol_status_label");

  switch (status) {
    case SFCGI_STATUS_REQUEST_COMPLETE: return "SFCGI_STATUS_REQUEST_COMPLETE";
    case SFCGI_STATUS_CANT_MPX_CONN:    return "SFCGI_STATUS_CANT_MPX_CONN";
    case SFCGI_STATUS_OVERLOADED:       return "SFCGI_STATUS_OVERLOADED";
    case SFCGI_STATUS_UNKNOWN_ROLE:     return "SFCGI_STATUS_UNKNOWN_ROLE";
    default:                            break;
  }

  assert(false && "Unreachable sfcgi_protocol_status_label");
  return "UNKNOWN_PROTO_STATUS";
}

#define SFCGI_FLAG_KEEP_CONN 1

typedef struct SFCGI_Header {
  uint8_t          version;
  SFCGI_HeaderType type;
  uint16_t         request_id;
  uint16_t         content_length;
  uint8_t          padding_length;
} SFCGI_Header;

typedef struct SFCGI_Body_BeginRequest {
  SFCGI_Role role;
  uint8_t    flags;
} SFCGI_Body_BeginRequest;

typedef struct SFCGI_Body_EndRequest {
  uint32_t          app_status;
  SFCGI_ProtoStatus protocol_status;
} SFCGI_Body_EndRequest;

typedef struct SFCGI_Body_UnknownType {
  uint8_t type;
} SFCGI_Body_UnknownType;

typedef union SFCGI_Body {
  SFCGI_Body_BeginRequest begin_request;
  SFCGI_Body_EndRequest   end_request;
  SFCGI_Body_UnknownType  unknown_type;
  const uint8_t          *data;
} SFCGI_Body;

typedef struct SFCGI_Record {
  SFCGI_Header header;
  SFCGI_Body   body;
} SFCGI_Record;

static inline bool sfcgi_is_management(const SFCGI_Header *header) {
  assert(header != NULL);
  return header->request_id == 0;
}

static inline bool sfcgi_is_stream(const SFCGI_Header *header) {
  assert(header != NULL);
  return header->type >= SFCGI_TYPE_PARAMS && header->type <= SFCGI_TYPE_DATA;
}

/*
 * Builders set the version, type and content length. Stream builders borrow
 * data until encoding. Split larger streams into chunks of at most 65535 bytes.
 * Pass NULL, 0 to end a stream.
 */
SFCGI_DEF SFCGI_Record sfcgi_begin_request(uint16_t request_id, SFCGI_Role role, uint8_t flags);
SFCGI_DEF SFCGI_Record sfcgi_abort_request(uint16_t request_id);
SFCGI_DEF SFCGI_Record sfcgi_end_request(uint16_t request_id, uint32_t app_status, SFCGI_ProtoStatus protocol_status);
SFCGI_DEF SFCGI_Record sfcgi_stdout(uint16_t request_id, const void *data, uint16_t data_len);
SFCGI_DEF SFCGI_Record sfcgi_stderr(uint16_t request_id, const void *data, uint16_t data_len);
SFCGI_DEF SFCGI_Record sfcgi_unknown_type(uint8_t type);

// Total wire size, including padding. Only the first eight bytes are needed.
SFCGI_DEF size_t sfcgi_peek_record_size(const uint8_t *data, size_t data_len);

/*
 * Codec arguments must be non-NULL. Return bytes consumed or written,
 * or 0 on failure without changing the output. Check protocol semantics
 * separately with sfcgi_is_header_correct().
 *
 * The record codec checks the exact content length of fixed-size records.
 * header.type selects body.begin_request, body.end_request or body.unknown_type.
 * Other records use body.data, which borrows the input until it is reused.
 * Empty raw bodies decode to NULL. Padding is never part of the body.
 */
SFCGI_DEF size_t sfcgi_record_decode(const uint8_t *data, size_t data_len, SFCGI_Record *record);
SFCGI_DEF size_t sfcgi_header_decode(const uint8_t *data, size_t data_len, SFCGI_Header *header);
SFCGI_DEF size_t sfcgi_begin_request_decode(const uint8_t *data, size_t data_len, SFCGI_Body_BeginRequest *body);
SFCGI_DEF size_t sfcgi_end_request_decode(const uint8_t *data, size_t data_len, SFCGI_Body_EndRequest *body);
SFCGI_DEF size_t sfcgi_unknown_type_decode(const uint8_t *data, size_t data_len, SFCGI_Body_UnknownType *body);

SFCGI_DEF size_t sfcgi_record_encode(const SFCGI_Record *record, uint8_t *data, size_t data_len);
SFCGI_DEF size_t sfcgi_header_encode(const SFCGI_Header *header, uint8_t *data, size_t data_len);
SFCGI_DEF size_t sfcgi_begin_request_encode(const SFCGI_Body_BeginRequest *body, uint8_t *data, size_t data_len);
SFCGI_DEF size_t sfcgi_end_request_encode(const SFCGI_Body_EndRequest *body, uint8_t *data, size_t data_len);
SFCGI_DEF size_t sfcgi_unknown_type_encode(const SFCGI_Body_UnknownType *body, uint8_t *data, size_t data_len);

SFCGI_DEF bool sfcgi_is_header_correct(const SFCGI_Header *header);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* end of include guard: SFCGI_H */

#ifdef SFCGI_IMPLEMENTATION

#include <string.h>

static SFCGI_Record sfcgi_make_record(SFCGI_HeaderType type, uint16_t request_id, uint16_t content_length) {
  SFCGI_LOG(TRACE, "%s(%u, %u, %u)", __func__, (unsigned)type, (unsigned)request_id, (unsigned)content_length);

  SFCGI_Record record;

  record.header.version        = 1;
  record.header.type           = type;
  record.header.request_id     = request_id;
  record.header.content_length = content_length;
  record.header.padding_length = 0;
  record.body.data             = NULL;

  return record;
}

SFCGI_DEF SFCGI_Record sfcgi_begin_request(uint16_t request_id, SFCGI_Role role, uint8_t flags) {
  SFCGI_LOG(TRACE, "%s(%u, %u, %u)", __func__, (unsigned)request_id, (unsigned)role, (unsigned)flags);

  SFCGI_Record record = sfcgi_make_record(SFCGI_TYPE_BEGIN_REQUEST, request_id, SFCGI_BEGIN_REQUEST_SIZE);

  record.body.begin_request.role  = role;
  record.body.begin_request.flags = flags;

  return record;
}

SFCGI_DEF SFCGI_Record sfcgi_abort_request(uint16_t request_id) {
  SFCGI_LOG(TRACE, "%s(%u)", __func__, (unsigned)request_id);

  return sfcgi_make_record(SFCGI_TYPE_ABORT_REQUEST, request_id, 0);
}

SFCGI_DEF SFCGI_Record sfcgi_end_request(uint16_t request_id, uint32_t app_status, SFCGI_ProtoStatus protocol_status) {
  SFCGI_LOG(TRACE, "%s(%u, %lu, %u)", __func__, (unsigned)request_id, (unsigned long)app_status, (unsigned)protocol_status);

  SFCGI_Record record = sfcgi_make_record(SFCGI_TYPE_END_REQUEST, request_id, SFCGI_END_REQUEST_SIZE);

  record.body.end_request.app_status      = app_status;
  record.body.end_request.protocol_status = protocol_status;

  return record;
}

SFCGI_DEF SFCGI_Record sfcgi_stdout(uint16_t request_id, const void *data, uint16_t data_len) {
  SFCGI_LOG(TRACE, "%s(%u, %p, %u)", __func__, (unsigned)request_id, (void *)data, (unsigned)data_len);

  assert(data != NULL || data_len == 0);

  SFCGI_Record record = sfcgi_make_record(SFCGI_TYPE_STDOUT, request_id, data_len);
  record.body.data    = (const uint8_t *)data;

  return record;
}

SFCGI_DEF SFCGI_Record sfcgi_stderr(uint16_t request_id, const void *data, uint16_t data_len) {
  SFCGI_LOG(TRACE, "%s(%u, %p, %u)", __func__, (unsigned)request_id, (void *)data, (unsigned)data_len);

  assert(data != NULL || data_len == 0);

  SFCGI_Record record = sfcgi_make_record(SFCGI_TYPE_STDERR, request_id, data_len);
  record.body.data    = (const uint8_t *)data;

  return record;
}

SFCGI_DEF SFCGI_Record sfcgi_unknown_type(uint8_t type) {
  SFCGI_LOG(TRACE, "%s(%u)", __func__, (unsigned)type);

  SFCGI_Record record           = sfcgi_make_record(SFCGI_TYPE_UNKNOWN_TYPE, 0, SFCGI_UNKNOWN_TYPE_SIZE);
  record.body.unknown_type.type = type;

  return record;
}

static bool sfcgi_check_content_length(const SFCGI_Header *header) {
  SFCGI_LOG(TRACE, "%s(%p)", __func__, (void *)header);

  uint16_t expected;

  switch (header->type) {
    case SFCGI_TYPE_BEGIN_REQUEST: expected = SFCGI_BEGIN_REQUEST_SIZE; break;
    case SFCGI_TYPE_ABORT_REQUEST: expected = 0; break;
    case SFCGI_TYPE_END_REQUEST:   expected = SFCGI_END_REQUEST_SIZE; break;
    case SFCGI_TYPE_UNKNOWN_TYPE:  expected = SFCGI_UNKNOWN_TYPE_SIZE; break;
    default:                       return true;
  }

  if (header->content_length != expected) {
    SFCGI_LOG(
      ERROR,
      "Invalid %s content length: have %u bytes, expected %u",
      sfcgi_header_type_label(header->type),
      (unsigned)header->content_length,
      (unsigned)expected
    );
    return false;
  }

  return true;
}

SFCGI_DEF size_t sfcgi_peek_record_size(const uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %zu)", __func__, (void *)data, data_len);

  assert(data != NULL);

  if (data_len < SFCGI_HEADER_SIZE) {
    SFCGI_LOG(ERROR, "Cannot read record size: have %zu bytes, need %zu", data_len, (size_t)SFCGI_HEADER_SIZE);
    return 0;
  }

  uint32_t size = SFCGI_HEADER_SIZE + ((uint32_t)data[4] << 8) + data[5] + data[6];

#if SIZE_MAX < SFCGI_MAX_RECORD_SIZE
  if (size > SIZE_MAX) {
    SFCGI_LOG(ERROR, "Record size exceeds SIZE_MAX: %lu", (unsigned long)size);
    return 0;
  }
#endif

  return (size_t)size;
}

SFCGI_DEF size_t sfcgi_record_decode(const uint8_t *data, size_t data_len, SFCGI_Record *record) {
  SFCGI_LOG(TRACE, "%s(%p, %zu, %p)", __func__, (void *)data, data_len, (void *)record);

  assert(data != NULL);
  assert(record != NULL);

  SFCGI_Record decoded;
  size_t       header_len = sfcgi_header_decode(data, data_len, &decoded.header);

  if (header_len == 0) {
    return 0;
  }

  if (!sfcgi_check_content_length(&decoded.header)) {
    return 0;
  }

  uint16_t content_len = decoded.header.content_length;
  uint32_t record_len  = (uint32_t)header_len + content_len + decoded.header.padding_length;

  if (data_len < record_len) {
    SFCGI_LOG(ERROR, "Cannot decode record: have %zu bytes, need %lu", data_len, (unsigned long)record_len);
    return 0;
  }

  const uint8_t *content = data + header_len;

#define SFCGI_INTERNAL_DECODE_BODY(T, fn)                        \
  do {                                                           \
    T body;                                                      \
                                                                 \
    if (sfcgi_##fn##_decode(content, content_len, &body) == 0) { \
      return 0;                                                  \
    }                                                            \
                                                                 \
    decoded.body.fn = body;                                      \
  } while (false);

  switch (decoded.header.type) {
    case SFCGI_TYPE_BEGIN_REQUEST: SFCGI_INTERNAL_DECODE_BODY(SFCGI_Body_BeginRequest, begin_request); break;
    case SFCGI_TYPE_END_REQUEST:   SFCGI_INTERNAL_DECODE_BODY(SFCGI_Body_EndRequest, end_request); break;
    case SFCGI_TYPE_UNKNOWN_TYPE:  SFCGI_INTERNAL_DECODE_BODY(SFCGI_Body_UnknownType, unknown_type); break;

    default:
      decoded.body.data = content_len > 0 ? content : NULL;
      break;
  }

#undef SFCGI_INTERNAL_DECODE_BODY

  *record = decoded;
  SFCGI_LOG(DEBUG, "Decoded record: request_id=%u size=%lu", (unsigned)record->header.request_id, (unsigned long)record_len);

  return (size_t)record_len;
}

SFCGI_DEF size_t sfcgi_header_decode(const uint8_t *data, size_t data_len, SFCGI_Header *header) {
  SFCGI_LOG(TRACE, "%s(%p, %zu, %p)", __func__, (void *)data, data_len, (void *)header);

  assert(data != NULL);
  assert(header != NULL);

  if (data_len < SFCGI_HEADER_SIZE) {
    SFCGI_LOG(ERROR, "Cannot decode header: have %zu bytes, need %zu", data_len, (size_t)SFCGI_HEADER_SIZE);
    return 0;
  }

  header->version        = data[0];
  header->type           = (SFCGI_HeaderType)data[1];
  header->request_id     = ((uint16_t)data[2] << 8) | data[3];
  header->content_length = ((uint16_t)data[4] << 8) | data[5];
  header->padding_length = data[6];

  if (header->type >= SFCGI_TYPE_BEGIN_REQUEST && header->type < SFCGI_HeaderType_COUNT) {
    SFCGI_LOG(
      DEBUG,
      "Decoded header: version=%u type=%s (%u) request_id=%u content_length=%u padding_length=%u",
      (unsigned)header->version,
      sfcgi_header_type_label(header->type),
      (unsigned)header->type,
      (unsigned)header->request_id,
      (unsigned)header->content_length,
      (unsigned)header->padding_length
    );
  } else {
    SFCGI_LOG(WARN, "Unrecognized record type: type=%u request_id=%u", (unsigned)header->type, (unsigned)header->request_id);
  }

  return SFCGI_HEADER_SIZE;
}

SFCGI_DEF size_t sfcgi_begin_request_decode(const uint8_t *data, size_t data_len, SFCGI_Body_BeginRequest *body) {
  SFCGI_LOG(TRACE, "%s(%p, %zu, %p)", __func__, (void *)data, data_len, (void *)body);

  assert(data != NULL);
  assert(body != NULL);

  if (data_len < SFCGI_BEGIN_REQUEST_SIZE) {
    SFCGI_LOG(ERROR, "Cannot decode BEGIN_REQUEST: have %zu bytes, need %zu", data_len, (size_t)SFCGI_BEGIN_REQUEST_SIZE);
    return 0;
  }

  body->role  = (SFCGI_Role)(((uint16_t)data[0] << 8) | data[1]);
  body->flags = data[2];

  if (body->role >= SFCGI_ROLE_RESPONDER && body->role < SFCGI_Role_COUNT) {
    SFCGI_LOG(
      DEBUG,
      "Decoded BEGIN_REQUEST: role=%s (%u) flags=0x%02X keep_conn=%u",
      sfcgi_role_label(body->role),
      (unsigned)body->role,
      (unsigned)body->flags,
      (unsigned)((body->flags & SFCGI_FLAG_KEEP_CONN) != 0)
    );
  } else {
    SFCGI_LOG(WARN, "Unrecognized BEGIN_REQUEST role: %u", (unsigned)body->role);
  }

  return SFCGI_BEGIN_REQUEST_SIZE;
}

SFCGI_DEF size_t sfcgi_end_request_decode(const uint8_t *data, size_t data_len, SFCGI_Body_EndRequest *body) {
  SFCGI_LOG(TRACE, "%s(%p, %zu, %p)", __func__, (void *)data, data_len, (void *)body);

  assert(data != NULL);
  assert(body != NULL);

  if (data_len < SFCGI_END_REQUEST_SIZE) {
    SFCGI_LOG(ERROR, "Cannot decode END_REQUEST: have %zu bytes, need %zu", data_len, (size_t)SFCGI_END_REQUEST_SIZE);
    return 0;
  }

  body->app_status = ((uint32_t)data[0] << 24) |
                     ((uint32_t)data[1] << 16) |
                     ((uint32_t)data[2] << 8) |
                     (uint32_t)data[3];

  body->protocol_status = (SFCGI_ProtoStatus)data[4];

  if (body->protocol_status < SFCGI_ProtocolStatus_COUNT) {
    SFCGI_LOG(
      DEBUG,
      "Decoded END_REQUEST: app_status=%lu protocol_status=%s (%u)",
      (unsigned long)body->app_status,
      sfcgi_protocol_status_label(body->protocol_status),
      (unsigned)body->protocol_status
    );
  } else {
    SFCGI_LOG(WARN, "Unrecognized END_REQUEST protocol status: %u", (unsigned)body->protocol_status);
  }

  return SFCGI_END_REQUEST_SIZE;
}

SFCGI_DEF size_t sfcgi_unknown_type_decode(const uint8_t *data, size_t data_len, SFCGI_Body_UnknownType *body) {
  SFCGI_LOG(TRACE, "%s(%p, %zu, %p)", __func__, (void *)data, data_len, (void *)body);

  assert(data != NULL);
  assert(body != NULL);

  if (data_len < SFCGI_UNKNOWN_TYPE_SIZE) {
    SFCGI_LOG(ERROR, "Cannot decode UNKNOWN_TYPE: have %zu bytes, need %zu", data_len, (size_t)SFCGI_UNKNOWN_TYPE_SIZE);
    return 0;
  }

  body->type = *data;

  SFCGI_LOG(DEBUG, "Decoded UNKNOWN_TYPE: type=%u", (unsigned)body->type);

  return SFCGI_UNKNOWN_TYPE_SIZE;
}

SFCGI_DEF size_t sfcgi_record_encode(const SFCGI_Record *record, uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %p, %zu)", __func__, (void *)record, (void *)data, data_len);

  assert(record != NULL);
  assert(data != NULL);

  const SFCGI_Header *header = &record->header;

  if (!sfcgi_check_content_length(header)) {
    return 0;
  }

  uint16_t content_len = header->content_length;
  uint32_t record_len  = (uint32_t)SFCGI_HEADER_SIZE + content_len + header->padding_length;

  if (data_len < record_len) {
    SFCGI_LOG(ERROR, "Cannot encode record: have %zu bytes, need %lu", data_len, (unsigned long)record_len);
    return 0;
  }

  // Encode the header separately so the raw body can overlap the output buffer.
  uint8_t encoded_header[SFCGI_HEADER_SIZE];

  if (sfcgi_header_encode(header, encoded_header, sizeof(encoded_header)) == 0) {
    return 0;
  }

  uint8_t *content = data + SFCGI_HEADER_SIZE;

#define SFCGI_INTERNAL_ENCODE_BODY(type)                                        \
  do {                                                                          \
    if (sfcgi_##type##_encode(&record->body.type, content, content_len) == 0) { \
      return 0;                                                                 \
    }                                                                           \
  } while (false);

  switch (header->type) {
    case SFCGI_TYPE_BEGIN_REQUEST: SFCGI_INTERNAL_ENCODE_BODY(begin_request); break;
    case SFCGI_TYPE_END_REQUEST:   SFCGI_INTERNAL_ENCODE_BODY(end_request); break;
    case SFCGI_TYPE_UNKNOWN_TYPE:  SFCGI_INTERNAL_ENCODE_BODY(unknown_type); break;

    default:                       {
      if (content_len > 0) {
        if (record->body.data == NULL) {
          SFCGI_LOG(ERROR, "Cannot encode record: NULL body with content_length=%u", (unsigned)content_len);
          return 0;
        }

        memmove(content, record->body.data, content_len);
      }
    } break;
  }

#undef SFCGI_INTERNAL_ENCODE_BODY

  memcpy(data, encoded_header, sizeof(encoded_header));

  if (header->padding_length > 0) {
    memset(content + content_len, 0, header->padding_length);
  }

  SFCGI_LOG(DEBUG, "Encoded record: request_id=%u size=%lu", (unsigned)header->request_id, (unsigned long)record_len);

  return (size_t)record_len;
}

SFCGI_DEF size_t sfcgi_header_encode(const SFCGI_Header *header, uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %p, %zu)", __func__, (void *)header, (void *)data, data_len);

  assert(header != NULL);
  assert(data != NULL);

  if (data_len < SFCGI_HEADER_SIZE) {
    SFCGI_LOG(ERROR, "Cannot encode header: have %zu bytes, need %zu", data_len, (size_t)SFCGI_HEADER_SIZE);
    return 0;
  }

  if ((uint8_t)header->type != header->type) {
    SFCGI_LOG(ERROR, "Record type does not fit in one byte: %u", (unsigned)header->type);
    return 0;
  }

  data[0] = header->version;
  data[1] = (uint8_t)header->type;
  data[2] = (uint8_t)(header->request_id >> 8);
  data[3] = (uint8_t)header->request_id;
  data[4] = (uint8_t)(header->content_length >> 8);
  data[5] = (uint8_t)header->content_length;
  data[6] = header->padding_length;
  data[7] = 0;

  SFCGI_LOG(
    DEBUG,
    "Encoded header: version=%u type=%u request_id=%u content_length=%u padding_length=%u",
    (unsigned)header->version,
    (unsigned)header->type,
    (unsigned)header->request_id,
    (unsigned)header->content_length,
    (unsigned)header->padding_length
  );

  return SFCGI_HEADER_SIZE;
}

SFCGI_DEF size_t sfcgi_begin_request_encode(const SFCGI_Body_BeginRequest *body, uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %p, %zu)", __func__, (void *)body, (void *)data, data_len);

  assert(body != NULL);
  assert(data != NULL);

  if (data_len < SFCGI_BEGIN_REQUEST_SIZE) {
    SFCGI_LOG(ERROR, "Cannot encode BEGIN_REQUEST: have %zu bytes, need %zu", data_len, (size_t)SFCGI_BEGIN_REQUEST_SIZE);
    return 0;
  }

  if ((uint16_t)body->role != body->role) {
    SFCGI_LOG(ERROR, "Role does not fit in two bytes: %u", (unsigned)body->role);
    return 0;
  }

  data[0] = (uint8_t)(body->role >> 8);
  data[1] = (uint8_t)body->role;
  data[2] = body->flags;
  memset(data + 3, 0, SFCGI_BEGIN_REQUEST_SIZE - 3);

  SFCGI_LOG(DEBUG, "Encoded BEGIN_REQUEST: role=%u flags=0x%02X", (unsigned)body->role, (unsigned)body->flags);

  return SFCGI_BEGIN_REQUEST_SIZE;
}

SFCGI_DEF size_t sfcgi_end_request_encode(const SFCGI_Body_EndRequest *body, uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %p, %zu)", __func__, (void *)body, (void *)data, data_len);

  assert(body != NULL);
  assert(data != NULL);

  if (data_len < SFCGI_END_REQUEST_SIZE) {
    SFCGI_LOG(ERROR, "Cannot encode END_REQUEST: have %zu bytes, need %zu", data_len, (size_t)SFCGI_END_REQUEST_SIZE);
    return 0;
  }

  if ((uint8_t)body->protocol_status != body->protocol_status) {
    SFCGI_LOG(ERROR, "Protocol status does not fit in one byte: %u", (unsigned)body->protocol_status);
    return 0;
  }

  data[0] = (uint8_t)(body->app_status >> 24);
  data[1] = (uint8_t)(body->app_status >> 16);
  data[2] = (uint8_t)(body->app_status >> 8);
  data[3] = (uint8_t)body->app_status;
  data[4] = (uint8_t)body->protocol_status;
  memset(data + 5, 0, SFCGI_END_REQUEST_SIZE - 5);

  SFCGI_LOG(
    DEBUG,
    "Encoded END_REQUEST: app_status=%lu protocol_status=%u",
    (unsigned long)body->app_status,
    (unsigned)body->protocol_status
  );

  return SFCGI_END_REQUEST_SIZE;
}

SFCGI_DEF size_t sfcgi_unknown_type_encode(const SFCGI_Body_UnknownType *body, uint8_t *data, size_t data_len) {
  SFCGI_LOG(TRACE, "%s(%p, %p, %zu)", __func__, (void *)body, (void *)data, data_len);

  assert(body != NULL);
  assert(data != NULL);

  if (data_len < SFCGI_UNKNOWN_TYPE_SIZE) {
    SFCGI_LOG(ERROR, "Cannot encode UNKNOWN_TYPE: have %zu bytes, need %zu", data_len, (size_t)SFCGI_UNKNOWN_TYPE_SIZE);
    return 0;
  }

  data[0] = body->type;
  memset(data + 1, 0, SFCGI_UNKNOWN_TYPE_SIZE - 1);

  SFCGI_LOG(DEBUG, "Encoded UNKNOWN_TYPE: type=%u", (unsigned)body->type);

  return SFCGI_UNKNOWN_TYPE_SIZE;
}

SFCGI_DEF bool sfcgi_is_header_correct(const SFCGI_Header *header) {
  SFCGI_LOG(TRACE, "%s(%p)", __func__, (void *)header);

  assert(header != NULL);

  if (header->version != 1) {
    SFCGI_LOG(WARN, "Invalid FastCGI version: %u (expected 1)", (unsigned)header->version);
    return false;
  }

  if (header->type == 0 || (uint8_t)header->type != header->type) {
    SFCGI_LOG(WARN, "Invalid FastCGI record type: %u", (unsigned)header->type);
    return false;
  }

  // Unknown management types are answered with FCGI_UNKNOWN_TYPE.
  if ((header->type >= SFCGI_TYPE_GET_VALUES) != sfcgi_is_management(header)) {
    SFCGI_LOG(WARN, "Invalid request ID %u for type %u", (unsigned)header->request_id, (unsigned)header->type);
    return false;
  }

  return sfcgi_check_content_length(header);
}

#endif /* SFCGI_IMPLEMENTATION */
