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

#ifdef __cplusplus
extern "C" {
#endif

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
    default:                           return "SFCGI_TYPE_UNRECOGNIZED";
  }

  assert(false && "Unreachable sfcgi_header_type_label");
}

typedef struct SFCGI_Header {
  uint8_t          version;
  SFCGI_HeaderType type;
  uint16_t         request_id;
  uint16_t         content_length;
  uint8_t          padding_length;
} SFCGI_Header;

typedef struct SFCGI_Record {
  SFCGI_Header header;
  uint8_t     *content;
} SFCGI_Record;

static inline bool sfcgi_is_management(const SFCGI_Header *const record) {
  return record->request_id == 0;
}

static inline bool sfcgi_is_stream(const SFCGI_Header *const record) {
  return record->type >= SFCGI_TYPE_PARAMS && record->type <= SFCGI_TYPE_DATA;
}

SFCGI_DEF SFCGI_Header sfcgi_header_decode(const uint8_t data[8]);
SFCGI_DEF void         sfcgi_header_encode(const SFCGI_Header *const header, uint8_t *data);
SFCGI_DEF bool         sfcgi_is_header_correct(const SFCGI_Header *const header);
SFCGI_DEF SFCGI_Record sfcgi_record_decode(const uint8_t *const data, size_t data_len);
SFCGI_DEF void         sfcgi_record_encode(const SFCGI_Record *record, uint8_t *data, size_t data_len);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* end of include guard: SFCGI_H */

#ifdef SFCGI_IMPLEMENTATION

SFCGI_DEF SFCGI_Header sfcgi_header_decode(const uint8_t data[8]) {
  SFCGI_Header header = {0};

  if (data == NULL) {
    SFCGI_LOG(ERROR, "Cannot decode header: %s is NULL", "data");
    return header;
  }

  header.version        = data[0];
  header.type           = (SFCGI_HeaderType)data[1];
  header.request_id     = ((uint16_t)data[2] << 8) + data[3];
  header.content_length = ((uint16_t)data[4] << 8) + data[5];
  header.padding_length = data[6];

  SFCGI_LOG(
    TRACE,
    "Decoded header: version=%u type=%s (%u) request_id=%u content_length=%u padding_length=%u",
    header.version,
    sfcgi_header_type_label(header.type),
    header.type,
    header.request_id,
    header.content_length,
    header.padding_length
  );

  return header;
}

SFCGI_DEF void sfcgi_header_encode(const SFCGI_Header *const header, uint8_t *data) {
  data[0] = header->version;
  data[1] = header->type;
  data[2] = header->request_id >> 8;
  data[3] = header->request_id;
  data[4] = header->content_length >> 8;
  data[5] = header->content_length;
  data[6] = header->padding_length;
  data[7] = 0;
}

SFCGI_DEF bool sfcgi_is_header_correct(const SFCGI_Header *const header) {
  if (header == NULL) {
    SFCGI_LOG(ERROR, "Cannot validate header: %s is NULL", "header");
    return false;
  }

  if (header->version != 1) {
    SFCGI_LOG(WARN, "Invalid FastCGI version: %u (expected 1)", header->version);
    return false;
  }

  if (header->type == 0) {
    SFCGI_LOG(WARN, "Reserved FastCGI record type: %u", header->type);
    return false;
  }

  if (header->type > SFCGI_TYPE_UNKNOWN_TYPE) {
    SFCGI_LOG(WARN, "Unrecognized FastCGI record type: %u", header->type);
    return false;
  }

  return true;
}

#endif /* end of include guard: SFCGI_IMPLEMENTATION */
