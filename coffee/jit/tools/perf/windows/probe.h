/* The timed hosts must not import any DLL under test before main. */
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

typedef int64_t (*new_fn)(void);
typedef int64_t (*load_fn)(int64_t, const void *, int64_t, char *, int64_t);
typedef int64_t (*call_fn)(int64_t, const char *, const int64_t *, int64_t,
                           int64_t *, char *, int64_t);
typedef int64_t (*close_fn)(int64_t);

static int64_t tick(void) {
    LARGE_INTEGER t;
    CHECK(QueryPerformanceCounter(&t));
    return t.QuadPart;
}

static void *read_image(const char *path, long *size) {
    FILE *f = fopen(path, "rb");
    CHECK(f && !fseek(f, 0, SEEK_END));
    *size = ftell(f);
    CHECK(*size > 0 && !fseek(f, 0, SEEK_SET));
    void *data = malloc((size_t)*size);
    CHECK(data && fread(data, 1, (size_t)*size, f) == (size_t)*size && !fclose(f));
    return data;
}
