#ifndef COFFEE_TEA_H
#define COFFEE_TEA_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TEA_ABI_VERSION 1
#define TEA_FMT 1
#define TEA_SYNTAX 2
#define TEA_INIT 4
#define TEA_LOCK_RECORD 8
#define TEA_TEST_FILTER 16
#define TEA_TOKENS 32
#define TEA_NODES 64
#define TEA_INVALID (-1)
#define TEA_REJECTED (-2)
#define TEA_SOURCE_MAX 1048576

int64_t tea_abi_version(void);
int64_t tea_capabilities(void);

/* Optional exports. Check capabilities before dynamic lookup. Byte spans
 * are borrowed for the call only. A NULL pointer requires a zero length.
 * Outputs return required size without a trailing NUL. Short buffers are
 * untouched. Negative returns mean bad argument (-1) or rejected data (-2).
 * Source and content lengths are limited to TEA_SOURCE_MAX bytes. */

/* Returns 1 if a change is needed, 0 if unchanged. */
int64_t tea_fmt_check(const void *source, int64_t size);
int64_t tea_fmt(const void *source, int64_t size, void *out, int64_t capacity);

/* Counts and capacity in records. UTF-8 byte offsets in [start, end).
 * Codes refer to this build's parser Ec enum. No type or ownership checks. */
typedef struct tea_diagnostic {
    int64_t code;
    int64_t start;
    int64_t end;
} tea_diagnostic;
int64_t tea_syntax(const void *source, int64_t size,
                   tea_diagnostic *out, int64_t capacity);

/* Counts and capacities in records, byte spans as above. Token kinds are
 * Tk values from this compiler, including layout and EOF. Line and column
 * use the lexer's one-based coordinates. */
typedef struct tea_token {
    int64_t kind, start, end, line, column;
} tea_token;
int64_t tea_tokens(const void *source, int64_t size,
                   tea_token *out, int64_t capacity);

/* Row zero is Program. Kinds follow this compiler's Nk. Child, next and
 * the three kind-specific links are zero-based row indices or -1. Spans
 * follow parser token anchors, including synthetic and recovered nodes. */
typedef struct tea_node {
    int64_t kind, start, end, child, next, link_a, link_b, link_c;
} tea_node;
int64_t tea_nodes(const void *source, int64_t size,
                  tea_node *out, int64_t capacity);

/* 0 = coffee.toml, 1 = src/main.cf, 2 = tests/test_main.cf.
 * Name up to 255 bytes. Templates only, no filesystem changes. */
int64_t tea_init_file(const void *name, int64_t size, int64_t index,
                      void *out, int64_t capacity);

/* One source record, not dependency resolution. Printable ASCII paths
 * and test basenames are limited to 4096 bytes. */
int64_t tea_lock_record(const void *path, int64_t n, const void *data,
                        int64_t size, void *out, int64_t capacity);
int64_t tea_test_leaf(const void *name, int64_t size);

#ifdef __cplusplus
}
#endif
#endif
