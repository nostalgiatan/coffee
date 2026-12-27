/* Linux POSIX library only. The host must trust the directory and its
 * ancestors. A checksum detects damage, it does not authenticate code.
 * Store one exact module snapshot per directory entry. A random identity
 * joins its units to that snapshot without rereading it on every call. */
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <stddef.h>
#include <stdio.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <unistd.h>

enum { UNIT_CACHE_LIMIT = 8 * 1024 * 1024 };

typedef struct {
    uint64_t nonce[2], checksum;
} module_identity;

typedef struct {
    module_identity module;
    dev_t device;
    ino_t inode;
    char path[];
} unit_cache;

typedef struct {
    char magic[8], tool[64];
    module_identity module;
    int64_t key;
    uint64_t checksum;
} cache_tag;

typedef struct {
    int64_t length;
    unsigned char bytes[];
} packed_record;

static uint64_t cache_extend(uint64_t hash, const unsigned char *p, size_t n) {
    for (size_t i = 0; i < n; ++i) hash = (hash ^ p[i]) * UINT64_C(1099511628211);
    return hash;
}

static uint64_t cache_sum(const void *p, size_t n) {
    return cache_extend(UINT64_C(14695981039346656037), p, n);
}

static uint64_t cache_checksum(const cache_tag *tag, const unsigned char *payload, size_t n) {
    return cache_extend(cache_sum(tag, offsetof(cache_tag, checksum)), payload, n);
}

static int cache_directory(const char *path, struct stat *info) {
    int fd = openat(AT_FDCWD, path, O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return -1;
    if (fstat(fd, info) || info->st_uid != geteuid() || (info->st_mode & 0777) != 0700) {
        close(fd);
        return -1;
    }
    return fd;
}

static int cache_input(int dir, const char *name, struct stat *info) {
    int fd = openat(dir, name, O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);
    if (fd < 0) return -1;
    if (fstat(fd, info) || !S_ISREG(info->st_mode) || info->st_uid != geteuid() ||
        (info->st_mode & 0077)) {
        close(fd);
        return -1;
    }
    return fd;
}

static int cache_read_all(int fd, void *data, size_t size) {
    unsigned char *p = data;
    while (size) {
        ssize_t n = read(fd, p, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        size -= (size_t)n;
        p += n;
    }
    return 1;
}

static int cache_write_all(int fd, const void *data, size_t size) {
    const unsigned char *p = data;
    while (size) {
        ssize_t n = write(fd, p, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return 0;
        size -= (size_t)n;
        p += n;
    }
    return 1;
}

/* Publish complete files only. First writer wins for a manifest, while
 * damaged individual images can be atomically replaced after recompiling. */
static int cache_publish(int dir, const char *name, const void *header, size_t nh,
                         const void *bytes, size_t n, int replace) {
    uint64_t salt;
    if (getrandom(&salt, sizeof salt, GRND_NONBLOCK) != (ssize_t)sizeof salt) return 0;
    char tmp[48];
    snprintf(tmp, sizeof tmp, ".cfjit-%016" PRIx64 ".tmp", salt);
    int fd = openat(dir, tmp, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return 0;
    int ok = cache_write_all(fd, header, nh) && cache_write_all(fd, bytes, n);
    if (close(fd)) ok = 0;
    if (ok && replace && !renameat(dir, tmp, dir, name)) return 1;
    ok = ok && !replace && !linkat(dir, tmp, dir, name, 0);
    unlinkat(dir, tmp, 0);
    return ok;
}

static int cache_manifest(int dir, const unsigned char *bytes, size_t n, module_identity *id) {
    /* The path hash is only a lookup hint. An existing manifest wins
     * exclusively after an exact byte comparison with the owned CFL2. */
    char name[72];
    uint64_t hash = cache_sum(bytes, n);
    snprintf(name, sizeof name, "module-%016" PRIx64 "-%zu.cfm", hash, n);
    struct stat info;
    int fd = cache_input(dir, name, &info);
    if (fd < 0 && errno == ENOENT) {
        if (getrandom(id->nonce, sizeof id->nonce, GRND_NONBLOCK) != (ssize_t)sizeof id->nonce) return 0;
        id->checksum = cache_extend(hash, (const unsigned char *)id->nonce, sizeof id->nonce);
        if (cache_publish(dir, name, id, sizeof *id, bytes, n, 0)) return 1;
        fd = cache_input(dir, name, &info);  /* A concurrent publisher may have won. */
    }
    if (fd < 0) return 0;
    int ok = info.st_size == (off_t)(sizeof *id + n) && cache_read_all(fd, id, sizeof *id) &&
             id->checksum == cache_extend(hash, (const unsigned char *)id->nonce, sizeof id->nonce);
    unsigned char part[16384];
    while (ok && n) {
        size_t length = n < sizeof part ? n : sizeof part;
        ok = cache_read_all(fd, part, length) && !memcmp(part, bytes, length);
        bytes += length;
        n -= length;
    }
    close(fd);
    return ok;
}

void cfjit_cache_prepare(int64_t ctx, int64_t module, const void *bytes, int64_t size) {
    const char *path = getenv("CFJIT_UNIT_CACHE");
    if (!path || *path != '/' || !bytes || size < 1 || module <= 0 || strlen(path) >= PATH_MAX) return;
    struct stat info;
    int dir = cache_directory(path, &info);
    if (dir < 0) return;
    unit_cache *cache = malloc(sizeof *cache + strlen(path) + 1);
    if (cache && cache_manifest(dir, bytes, (size_t)size, &cache->module)) {
        cache->device = info.st_dev;
        cache->inode = info.st_ino;
        strcpy(cache->path, path);
        acquire();
        generation *g = lookup(ctx, module);
        if (g && !g->stopped && !g->cache) {
            g->cache = cache;
            cache = NULL;
        }
        release();
    }
    free(cache);
    close(dir);
}

/* Only used during a materialization callback. Cancellation cannot free
 * its immutable cache registration until the caller or worker returns. */
static const unit_cache *cache_registration(int64_t ctx, int64_t module) {
    acquire();
    generation *g = lookup(ctx, module);
    const unit_cache *cache = g && !g->stopped ? g->cache : NULL;
    release();
    return cache;
}

int64_t cfjit_cache_enabled(int64_t ctx, int64_t module) {
    return cache_registration(ctx, module) != NULL;
}

static int cache_location(int64_t ctx, int64_t module, int64_t key, cache_tag *tag, char *name) {
    const unit_cache *cache = cache_registration(ctx, module);
    if (!cache || key < 0) return -1;
    struct stat info;
    int dir = cache_directory(cache->path, &info);
    if (dir < 0) return -1;
    if (info.st_dev != cache->device || info.st_ino != cache->inode) {
        close(dir);
        return -1;
    }
    _Static_assert(sizeof(CFJIT_UNIT_CACHE_TOOL) == 65, "expected a SHA-256 build ID");
    memcpy(tag->magic, "CFUNIT01", 8);
    memcpy(tag->tool, CFJIT_UNIT_CACHE_TOOL, sizeof tag->tool);
    tag->module = cache->module;
    tag->key = key;
    snprintf(name, 160, "unit-%016" PRIx64 "%016" PRIx64 "-%s-%016" PRIx64 ".cim",
             tag->module.nonce[0], tag->module.nonce[1], CFJIT_UNIT_CACHE_TOOL, (uint64_t)key);
    return dir;
}

void *cfjit_cache_fetch(int64_t ctx, int64_t module, int64_t key) {
    char name[160];
    cache_tag expected, stored;
    int dir = cache_location(ctx, module, key, &expected, name);
    if (dir < 0) return NULL;
    struct stat info;
    int fd = cache_input(dir, name, &info);
    close(dir);
    if (fd < 0) return NULL;
    packed_record *result = NULL;
    off_t n = info.st_size - (off_t)sizeof stored;
    if (n > 0 && n <= UNIT_CACHE_LIMIT && cache_read_all(fd, &stored, sizeof stored) &&
        !memcmp(&stored, &expected, offsetof(cache_tag, checksum))) {
        result = malloc(sizeof *result + (size_t)n);
        if (result) {
            result->length = n;
            if (!cache_read_all(fd, result->bytes, (size_t)n) ||
                stored.checksum != cache_checksum(&stored, result->bytes, (size_t)n)) {
                free(result);
                result = NULL;
            }
        }
    }
    close(fd);
    return result;
}

void cfjit_cache_drop(void *p) { free(p); }

void cfjit_cache_store(int64_t ctx, int64_t module, int64_t key, const int64_t *words, int64_t n) {
    if (n < 1 || n > UNIT_CACHE_LIMIT || !words) return;
    char name[160];
    cache_tag tag;
    int dir = cache_location(ctx, module, key, &tag, name);
    if (dir < 0) return;
    unsigned char *bytes = malloc((size_t)n);
    if (bytes) {
        for (int64_t i = 0; i < n; ++i) bytes[i] = (unsigned char)words[i];
        tag.checksum = cache_checksum(&tag, bytes, (size_t)n);
        cache_publish(dir, name, &tag, sizeof tag, bytes, (size_t)n, 1);
        free(bytes);
    }
    close(dir);
}
