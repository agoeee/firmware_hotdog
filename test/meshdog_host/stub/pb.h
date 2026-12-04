// PC stand-in for nanopb: just enough for the generated struct definitions.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#define PB_PROTO_HEADER_VERSION 40
typedef uint_least16_t pb_size_t;
typedef uint8_t pb_byte_t;
typedef struct pb_msgdesc_s pb_msgdesc_t;
struct pb_msgdesc_s { int unused; };
typedef struct pb_istream_s pb_istream_t;
typedef struct pb_ostream_s pb_ostream_t;
typedef struct pb_field_iter_s pb_field_iter_t;
typedef struct pb_extension_type_s { int unused; } pb_extension_type_t;
typedef struct pb_extension_s { int unused; } pb_extension_t;
typedef struct pb_callback_s { void *funcs; void *arg; } pb_callback_t;
#define PB_BYTES_ARRAY_T(n) struct { pb_size_t size; pb_byte_t bytes[n]; }
#ifdef __cplusplus
extern "C" {
#endif
bool pb_default_field_callback(pb_istream_t *istream, pb_ostream_t *ostream, const pb_field_iter_t *field);
#ifdef __cplusplus
}
#endif
