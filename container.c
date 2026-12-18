#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <ctype.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>

#include "container.h"
#include "huffman.h"
#include "decode.h"

#ifdef _WIN32
#include <direct.h>
#define ARC_MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#include <sys/types.h>
#define ARC_MKDIR(p) mkdir((p), 0755)
#endif

#define ARC_HEADER_SIZE 32u
#define ARC_ENTRY_FIXED 28u
#define ARC_MAX_PATH 1024u

typedef struct {
    char *path;
    unsigned long long orig_size;
    unsigned long long payload_size;
    unsigned long long payload_offset;
} ArcEntry;

static unsigned long arc_temp_seq = 0;

static void put_u16le(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)(v & 0xFFu);
    p[1] = (unsigned char)((v >> 8) & 0xFFu);
}

static void put_u32le(unsigned char *p, unsigned int v)
{
    int i;
    for (i = 0; i < 4; i++) {
        p[i] = (unsigned char)(v & 0xFFu);
        v >>= 8;
    }
}

static void put_u64le(unsigned char *p, unsigned long long v)
{
    int i;
    for (i = 0; i < 8; i++) {
        p[i] = (unsigned char)(v & 0xFFu);
        v >>= 8;
    }
}

static unsigned int get_u16le(const unsigned char *p)
{
    return (unsigned int)p[0] | ((unsigned int)p[1] << 8);
}

static unsigned int get_u32le(const unsigned char *p)
{
    unsigned int v = 0;
    int i;
    for (i = 3; i >= 0; i--) {
        v = (v << 8) | (unsigned int)p[i];
    }
    return v;
}

static unsigned long long get_u64le(const unsigned char *p)
{
    unsigned long long v = 0;
    int i;
    for (i = 7; i >= 0; i--) {
        v = (v << 8) | (unsigned long long)p[i];
    }
    return v;
}

static int write_header(FILE *fp,
                        unsigned int count,
                        unsigned long long dir_offset,
                        unsigned long long dir_size)
{
    unsigned char h[ARC_HEADER_SIZE];

    memset(h, 0, sizeof(h));
    h[0] = 'H';
    h[1] = 'F';
    h[2] = 'A';
    h[3] = 'R';
    h[4] = 0x01;
    h[5] = 0x00;
    put_u32le(h + 8, count);
    put_u64le(h + 12, dir_offset);
    put_u64le(h + 20, dir_size);

    if (fseek(fp, 0, SEEK_SET) != 0) {
        return ARC_EIO;
    }
    if (fwrite(h, 1, sizeof(h), fp) != sizeof(h)) {
        return ARC_EIO;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        return ARC_EIO;
    }
    return ARC_OK;
}

static int normalize_entry_path(const char *in, char *out, size_t cap)
{
    const char *p = in;
    size_t olen = 0;

    if (in == NULL || out == NULL || cap == 0) {
        return ARC_EINVAL;
    }
    if (in[0] == '\0' || in[0] == '/' || in[0] == '\\') {
        return ARC_EPATH;
    }
    if (isalpha((unsigned char)in[0]) && in[1] == ':') {
        return ARC_EPATH;
    }

    while (*p != '\0') {
        const char *start = p;
        size_t seglen = 0;

        while (*p != '\0' && *p != '/' && *p != '\\') {
            p++;
            seglen++;
        }

        if (seglen == 0) {
            return ARC_EPATH;
        }
        if (seglen == 1 && start[0] == '.') {
            return ARC_EPATH;
        }
        if (seglen == 2 && start[0] == '.' && start[1] == '.') {
            return ARC_EPATH;
        }

        if (olen + (olen > 0 ? 1u : 0u) + seglen + 1u > cap) {
            return ARC_EPATH;
        }
        if (olen > 0) {
            out[olen++] = '/';
        }
        memcpy(out + olen, start, seglen);
        olen += seglen;

        if (*p != '\0') {
            p++;
            if (*p == '\0') {
                return ARC_EPATH;
            }
        }
    }

    if (olen == 0) {
        return ARC_EPATH;
    }
    out[olen] = '\0';
    return ARC_OK;
}

static int make_temp_path(const char *archive_path, char tag,
                          char *out, size_t cap)
{
    int n;

    arc_temp_seq++;
    n = snprintf(out, cap, "%s.%c%lu.tmp", archive_path, tag, arc_temp_seq);
    if (n < 0 || (size_t)n >= cap) {
        return ARC_EINVAL;
    }
    return ARC_OK;
}

static int read_payload_info(const char *path,
                             unsigned long long *orig_size,
                             unsigned long long *payload_size)
{
    FILE *fp;
    unsigned char hdr[16];
    long end;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        return ARC_EIO;
    }

    if (fread(hdr, 1, sizeof(hdr), fp) != sizeof(hdr)) {
        fclose(fp);
        return ARC_EBADFMT;
    }
    if (hdr[0] != 'H' || hdr[1] != 'F' || hdr[2] != 0x01 ||
        (hdr[3] != 0x00 && hdr[3] != 0x01)) {
        fclose(fp);
        return ARC_EBADFMT;
    }

    *orig_size = get_u64le(hdr + 4);

    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return ARC_EIO;
    }
    end = ftell(fp);
    if (end < 16) {
        fclose(fp);
        return ARC_EBADFMT;
    }

    *payload_size = (unsigned long long)end;
    fclose(fp);
    return ARC_OK;
}

static int append_file(FILE *arc, const char *path)
{
    FILE *in;
    unsigned char buf[8192];
    size_t n;

    in = fopen(path, "rb");
    if (in == NULL) {
        return ARC_EIO;
    }

    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, arc) != n) {
            fclose(in);
            return ARC_EIO;
        }
    }

    if (ferror(in)) {
        fclose(in);
        return ARC_EIO;
    }

    fclose(in);
    return ARC_OK;
}

static void free_entries(ArcEntry *entries, size_t count)
{
    size_t i;

    if (entries == NULL) {
        return;
    }
    for (i = 0; i < count; i++) {
        free(entries[i].path);
    }
    free(entries);
}

int arc_pack(const char *archive_path,
             const char *const *src_paths,
             const char *const *entry_paths,
             size_t count)
{
    FILE *arc = NULL;
    ArcEntry *entries = NULL;
    unsigned char zero[ARC_HEADER_SIZE];
    unsigned long long dir_offset = 0;
    unsigned long long dir_size = 0;
    char tmp[ARC_MAX_PATH];
    int have_tmp = 0;
    int rc = ARC_OK;
    size_t i;

    if (archive_path == NULL) {
        return ARC_EINVAL;
    }
    if (count > 0xFFFFFFFFu) {
        return ARC_EINVAL;
    }
    if (count > 0 && (src_paths == NULL || entry_paths == NULL)) {
        return ARC_EINVAL;
    }

    if (count > 0) {
        entries = (ArcEntry *)calloc(count, sizeof(ArcEntry));
        if (entries == NULL) {
            return ARC_ENOMEM;
        }
    }

    arc = fopen(archive_path, "w+b");
    if (arc == NULL) {
        free_entries(entries, count);
        return ARC_EIO;
    }

    memset(zero, 0, sizeof(zero));
    if (fwrite(zero, 1, sizeof(zero), arc) != sizeof(zero)) {
        rc = ARC_EIO;
        goto fail;
    }

    for (i = 0; i < count; i++) {
        char name[ARC_MAX_PATH];
        size_t j;
        long payload_offset;
        int n;

        rc = normalize_entry_path(entry_paths[i], name, sizeof(name));
        if (rc != ARC_OK) {
            goto fail;
        }

        for (j = 0; j < i; j++) {
            if (strcmp(entries[j].path, name) == 0) {
                rc = ARC_EINVAL;
                goto fail;
            }
        }

        rc = make_temp_path(archive_path, 'p', tmp, sizeof(tmp));
        if (rc != ARC_OK) {
            goto fail;
        }
        have_tmp = 1;

        if (huf_compress(src_paths[i], tmp) != HUF_OK) {
            rc = ARC_EIO;
            goto fail;
        }

        rc = read_payload_info(tmp, &entries[i].orig_size,
                               &entries[i].payload_size);
        if (rc != ARC_OK) {
            goto fail;
        }

        payload_offset = ftell(arc);
        if (payload_offset < 0) {
            rc = ARC_EIO;
            goto fail;
        }

        rc = append_file(arc, tmp);
        if (rc != ARC_OK) {
            goto fail;
        }
        remove(tmp);
        have_tmp = 0;

        n = (int)strlen(name);
        if (n < 0 || (size_t)n >= ARC_MAX_PATH) {
            rc = ARC_EPATH;
            goto fail;
        }

        entries[i].path = (char *)malloc((size_t)n + 1u);
        if (entries[i].path == NULL) {
            rc = ARC_ENOMEM;
            goto fail;
        }
        memcpy(entries[i].path, name, (size_t)n + 1u);
        entries[i].payload_offset = (unsigned long long)payload_offset;
    }

    {
        long pos = ftell(arc);
        if (pos < 0) {
            rc = ARC_EIO;
            goto fail;
        }
        dir_offset = (unsigned long long)pos;
    }

    for (i = 0; i < count; i++) {
        unsigned char rec[ARC_ENTRY_FIXED];
        size_t plen = strlen(entries[i].path);

        if (plen == 0 || plen > 0xFFFFu) {
            rc = ARC_EPATH;
            goto fail;
        }

        memset(rec, 0, sizeof(rec));
        put_u16le(rec + 0, (unsigned int)plen);
        rec[2] = 1;
        rec[3] = 0;
        put_u64le(rec + 4, entries[i].orig_size);
        put_u64le(rec + 12, entries[i].payload_size);
        put_u64le(rec + 20, entries[i].payload_offset);

        if (fwrite(rec, 1, sizeof(rec), arc) != sizeof(rec)) {
            rc = ARC_EIO;
            goto fail;
        }
        if (fwrite(entries[i].path, 1, plen, arc) != plen) {
            rc = ARC_EIO;
            goto fail;
        }
    }

    {
        long pos = ftell(arc);
        if (pos < 0 || (unsigned long long)pos < dir_offset) {
            rc = ARC_EIO;
            goto fail;
        }
        dir_size = (unsigned long long)pos - dir_offset;
    }

    rc = write_header(arc, (unsigned int)count, dir_offset, dir_size);
    if (rc != ARC_OK) {
        goto fail;
    }

    if (fclose(arc) != 0) {
        arc = NULL;
        rc = ARC_EIO;
        goto fail;
    }
    arc = NULL;

    free_entries(entries, count);
    return ARC_OK;

fail:
    if (have_tmp) {
        remove(tmp);
    }
    if (arc != NULL) {
        fclose(arc);
    }
    remove(archive_path);
    free_entries(entries, count);
    return rc;
}

static int mkdir_p(const char *path)
{
    char tmp[ARC_MAX_PATH];
    size_t len;
    size_t i;

    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    len = strlen(path);
    if (len >= sizeof(tmp)) {
        return -1;
    }
    memcpy(tmp, path, len + 1u);

    while (len > 1 && (tmp[len - 1] == '/' || tmp[len - 1] == '\\')) {
        tmp[--len] = '\0';
    }

    for (i = 1; i < len; i++) {
        if (tmp[i] == '/' || tmp[i] == '\\') {
            char save = tmp[i];
            tmp[i] = '\0';

            if (!(strlen(tmp) == 2 && isalpha((unsigned char)tmp[0]) &&
                  tmp[1] == ':')) {
                if (ARC_MKDIR(tmp) != 0 && errno != EEXIST) {
                    return -1;
                }
            }
            tmp[i] = save;
        }
    }

    if (ARC_MKDIR(tmp) != 0 && errno != EEXIST) {
        return -1;
    }
    return 0;
}

static int ensure_parent_dir(const char *path)
{
    char tmp[ARC_MAX_PATH];
    char *slash;
    size_t len = strlen(path);

    if (len >= sizeof(tmp)) {
        return -1;
    }
    memcpy(tmp, path, len + 1u);

    slash = strrchr(tmp, '/');
    if (slash == NULL) {
        return 0;
    }
    *slash = '\0';
    if (tmp[0] == '\0') {
        return 0;
    }
    return mkdir_p(tmp);
}

static int copy_payload_to_file(FILE *arc,
                                unsigned long long offset,
                                unsigned long long size,
                                const char *path)
{
    FILE *out;
    unsigned char buf[8192];
    unsigned long long remaining = size;

    if (fseek(arc, (long)offset, SEEK_SET) != 0) {
        return ARC_EIO;
    }

    out = fopen(path, "wb");
    if (out == NULL) {
        return ARC_EIO;
    }

    while (remaining > 0) {
        size_t want;
        size_t got;

        if (remaining > (unsigned long long)sizeof(buf)) {
            want = sizeof(buf);
        } else {
            want = (size_t)remaining;
        }

        got = fread(buf, 1, want, arc);
        if (got != want) {
            fclose(out);
            return ferror(arc) ? ARC_EIO : ARC_EBADFMT;
        }
        if (fwrite(buf, 1, got, out) != got) {
            fclose(out);
            return ARC_EIO;
        }
        remaining -= (unsigned long long)got;
    }

    if (fclose(out) != 0) {
        return ARC_EIO;
    }
    return ARC_OK;
}

int arc_extract(const char *archive_path, const char *out_dir)
{
    FILE *arc = NULL;
    unsigned char hdr[ARC_HEADER_SIZE];
    unsigned int count;
    unsigned long long dir_offset;
    unsigned long long dir_size;
    unsigned char *dir_data = NULL;
    long end;
    size_t idx = 0;
    unsigned int i;
    int rc = ARC_OK;

    if (archive_path == NULL || out_dir == NULL || out_dir[0] == '\0') {
        return ARC_EINVAL;
    }

    arc = fopen(archive_path, "rb");
    if (arc == NULL) {
        return ARC_EIO;
    }

    if (fread(hdr, 1, sizeof(hdr), arc) != sizeof(hdr)) {
        rc = ARC_EBADFMT;
        goto done;
    }
    if (hdr[0] != 'H' || hdr[1] != 'F' || hdr[2] != 'A' || hdr[3] != 'R' ||
        hdr[4] != 0x01 || hdr[5] != 0x00) {
        rc = ARC_EBADFMT;
        goto done;
    }

    count = get_u32le(hdr + 8);
    dir_offset = get_u64le(hdr + 12);
    dir_size = get_u64le(hdr + 20);

    if (fseek(arc, 0, SEEK_END) != 0) {
        rc = ARC_EIO;
        goto done;
    }
    end = ftell(arc);
    if (end < 0) {
        rc = ARC_EIO;
        goto done;
    }

    if (dir_offset < ARC_HEADER_SIZE ||
        dir_offset > (unsigned long long)end ||
        dir_size > (unsigned long long)end - dir_offset) {
        rc = ARC_EBADFMT;
        goto done;
    }
    if (dir_size > 64ULL * 1024ULL * 1024ULL) {
        rc = ARC_EBADFMT;
        goto done;
    }

    if (dir_size > 0) {
        dir_data = (unsigned char *)malloc((size_t)dir_size);
        if (dir_data == NULL) {
            rc = ARC_ENOMEM;
            goto done;
        }
        if (fseek(arc, (long)dir_offset, SEEK_SET) != 0) {
            rc = ARC_EIO;
            goto done;
        }
        if (fread(dir_data, 1, (size_t)dir_size, arc) != (size_t)dir_size) {
            rc = ARC_EBADFMT;
            goto done;
        }
    }

    if (mkdir_p(out_dir) != 0) {
        rc = ARC_EIO;
        goto done;
    }

    for (i = 0; i < count; i++) {
        unsigned int path_len;
        unsigned char type;
        unsigned char flags;
        unsigned long long orig_size;
        unsigned long long payload_size;
        unsigned long long payload_offset;
        char name[ARC_MAX_PATH];
        char norm[ARC_MAX_PATH];
        char full[ARC_MAX_PATH];
        char tmp[ARC_MAX_PATH];
        int n;

        if (dir_size - idx < ARC_ENTRY_FIXED) {
            rc = ARC_EBADFMT;
            goto done;
        }

        path_len = get_u16le(dir_data + idx);
        type = dir_data[idx + 2];
        flags = dir_data[idx + 3];
        orig_size = get_u64le(dir_data + idx + 4);
        payload_size = get_u64le(dir_data + idx + 12);
        payload_offset = get_u64le(dir_data + idx + 20);
        idx += ARC_ENTRY_FIXED;

        if (path_len == 0 || path_len >= ARC_MAX_PATH ||
            dir_size - idx < path_len) {
            rc = ARC_EBADFMT;
            goto done;
        }
                if (flags != 0 || (type != 1 && type != 2)) {
            rc = ARC_EBADFMT;
            goto done;
        }
        if (type == 1) {
            if (payload_size < 16 ||
                payload_offset < ARC_HEADER_SIZE ||
                payload_offset > dir_offset ||
                payload_size > dir_offset - payload_offset) {
                rc = ARC_EBADFMT;
                goto done;
            }
        } else {
            if (payload_size != 0 || payload_offset != 0) {
                rc = ARC_EBADFMT;
                goto done;
            }
        }

        memcpy(name, dir_data + idx, path_len);
        name[path_len] = '\0';
        idx += path_len;

        rc = normalize_entry_path(name, norm, sizeof(norm));
        if (rc != ARC_OK) {
            goto done;
        }

        n = snprintf(full, sizeof(full), "%s/%s", out_dir, norm);
        if (n < 0 || (size_t)n >= sizeof(full)) {
            rc = ARC_EPATH;
            goto done;
        }

        if (type == 2) {
            if (mkdir_p(full) != 0) {
                rc = ARC_EIO;
                goto done;
            }
            continue;
        }

        if (ensure_parent_dir(full) != 0) {
            rc = ARC_EIO;
            goto done;
        }

        rc = make_temp_path(archive_path, 'e', tmp, sizeof(tmp));
        if (rc != ARC_OK) {
            goto done;
        }

        rc = copy_payload_to_file(arc, payload_offset, payload_size, tmp);
        if (rc != ARC_OK) {
            remove(tmp);
            goto done;
        }

        {
            int drc = huf_decompress(tmp, full);
            rc = (drc == DEC_OK) ? ARC_OK :
                 (drc == DEC_EIO ? ARC_EIO : ARC_EBADFMT);
        }
        remove(tmp);
        if (rc != ARC_OK) {
            goto done;
        }

        (void)orig_size;
    }

    rc = ARC_OK;

done:
    if (dir_data != NULL) {
        free(dir_data);
    }
    if (arc != NULL) {
        fclose(arc);
    }
    return rc;
}

typedef struct {
    char **srcs;
    char **names;
    size_t count;
    size_t cap;
} TreeList;

static char *dup_string(const char *s)
{
    size_t n = strlen(s) + 1u;
    char *p = (char *)malloc(n);

    if (p != NULL) {
        memcpy(p, s, n);
    }
    return p;
}

static int join_path(char *out, size_t cap, const char *a, const char *b)
{
    int n;

    if (a != NULL && a[0] != '\0') {
        n = snprintf(out, cap, "%s/%s", a, b);
    } else {
        n = snprintf(out, cap, "%s", b);
    }

    if (n < 0 || (size_t)n >= cap) {
        return ARC_EPATH;
    }
    return ARC_OK;
}

static void tree_list_free(TreeList *list)
{
    size_t i;

    for (i = 0; i < list->count; i++) {
        free(list->srcs[i]);
        free(list->names[i]);
    }
    free(list->srcs);
    free(list->names);
    list->srcs = NULL;
    list->names = NULL;
    list->count = 0;
    list->cap = 0;
}

static int tree_list_add(TreeList *list, const char *src, const char *name)
{
    char *src_copy;
    char *name_copy;
    char **new_srcs;
    char **new_names;
    size_t new_cap;

    if (list->count == list->cap) {
        new_cap = (list->cap == 0) ? 8u : list->cap * 2u;

        new_srcs = (char **)realloc(list->srcs, new_cap * sizeof(char *));
        if (new_srcs == NULL) {
            return ARC_ENOMEM;
        }
        list->srcs = new_srcs;

        new_names = (char **)realloc(list->names, new_cap * sizeof(char *));
        if (new_names == NULL) {
            return ARC_ENOMEM;
        }
        list->names = new_names;
        list->cap = new_cap;
    }

    src_copy = dup_string(src);
    if (src_copy == NULL) {
        return ARC_ENOMEM;
    }

    name_copy = dup_string(name);
    if (name_copy == NULL) {
        free(src_copy);
        return ARC_ENOMEM;
    }

    list->srcs[list->count] = src_copy;
    list->names[list->count] = name_copy;
    list->count++;

    return ARC_OK;
}

static int append_dir_records(const char *archive_path,
                              char **names,
                              size_t count)
{
    FILE *arc;
    unsigned char hdr[ARC_HEADER_SIZE];
    unsigned int old_count;
    unsigned long long dir_offset;
    unsigned long long dir_size;
    unsigned long long added = 0;
    unsigned int new_count;
    long end;
    size_t i;
    int rc = ARC_OK;

    if (count == 0) {
        return ARC_OK;
    }

    arc = fopen(archive_path, "r+b");
    if (arc == NULL) {
        return ARC_EIO;
    }

    if (fread(hdr, 1, sizeof(hdr), arc) != sizeof(hdr)) {
        rc = ARC_EBADFMT;
        goto done;
    }
    if (hdr[0] != 'H' || hdr[1] != 'F' || hdr[2] != 'A' || hdr[3] != 'R' ||
        hdr[4] != 0x01 || hdr[5] != 0x00) {
        rc = ARC_EBADFMT;
        goto done;
    }

    old_count = get_u32le(hdr + 8);
    dir_offset = get_u64le(hdr + 12);
    dir_size = get_u64le(hdr + 20);

    if (fseek(arc, 0, SEEK_END) != 0) {
        rc = ARC_EIO;
        goto done;
    }
    end = ftell(arc);
    if (end < 0) {
        rc = ARC_EIO;
        goto done;
    }

    if (dir_offset + dir_size != (unsigned long long)end) {
        rc = ARC_EBADFMT;
        goto done;
    }

    if (count > 0xFFFFFFFFu ||
        old_count > 0xFFFFFFFFu - (unsigned int)count) {
        rc = ARC_ENOMEM;
        goto done;
    }
    new_count = old_count + (unsigned int)count;

    for (i = 0; i < count; i++) {
        unsigned char rec[ARC_ENTRY_FIXED];
        size_t plen = strlen(names[i]);

        if (plen == 0 || plen > 0xFFFFu) {
            rc = ARC_EPATH;
            goto done;
        }

        memset(rec, 0, sizeof(rec));
        put_u16le(rec + 0, (unsigned int)plen);
        rec[2] = 2;
        rec[3] = 0;

        if (fwrite(rec, 1, sizeof(rec), arc) != sizeof(rec)) {
            rc = ARC_EIO;
            goto done;
        }
        if (fwrite(names[i], 1, plen, arc) != plen) {
            rc = ARC_EIO;
            goto done;
        }

        added += (unsigned long long)sizeof(rec) +
                 (unsigned long long)plen;
    }

    rc = write_header(arc, new_count, dir_offset, dir_size + added);
    if (rc != ARC_OK) {
        goto done;
    }

    if (fclose(arc) != 0) {
        arc = NULL;
        rc = ARC_EIO;
        goto done;
    }
    arc = NULL;

done:
    if (arc != NULL) {
        fclose(arc);
    }
    return rc;
}

static int walk_tree(const char *disk_dir,
                     const char *rel,
                     const char *prefix,
                     TreeList *files,
                     TreeList *dirs)
{
    DIR *dir;
    struct dirent *de;
    int rc = ARC_OK;

    dir = opendir(disk_dir);
    if (dir == NULL) {
        return ARC_EIO;
    }

    while ((de = readdir(dir)) != NULL) {
        char disk_path[ARC_MAX_PATH];
        char rel_path[ARC_MAX_PATH];
        char entry_path[ARC_MAX_PATH];
        struct stat st;

        if (strcmp(de->d_name, ".") == 0 ||
            strcmp(de->d_name, "..") == 0) {
            continue;
        }

        rc = join_path(disk_path, sizeof(disk_path), disk_dir, de->d_name);
        if (rc != ARC_OK) {
            break;
        }
        rc = join_path(rel_path, sizeof(rel_path), rel, de->d_name);
        if (rc != ARC_OK) {
            break;
        }
        rc = join_path(entry_path, sizeof(entry_path), prefix, rel_path);
        if (rc != ARC_OK) {
            break;
        }

        if (stat(disk_path, &st) != 0) {
            rc = ARC_EIO;
            break;
        }

        if (S_ISDIR(st.st_mode)) {
            rc = tree_list_add(dirs, disk_path, entry_path);
            if (rc != ARC_OK) {
                break;
            }
            rc = walk_tree(disk_path, rel_path, prefix, files, dirs);
            if (rc != ARC_OK) {
                break;
            }
        } else if (S_ISREG(st.st_mode)) {
            rc = tree_list_add(files, disk_path, entry_path);
            if (rc != ARC_OK) {
                break;
            }
        }
    }

    closedir(dir);
    return rc;
}

int arc_pack_tree(const char *archive_path,
                  const char *disk_dir,
                  const char *entry_prefix)
{
    TreeList files;
    TreeList dirs;
    char prefix[ARC_MAX_PATH];
    char raw_prefix[ARC_MAX_PATH];
    size_t len;
    int rc;

    if (archive_path == NULL || disk_dir == NULL) {
        return ARC_EINVAL;
    }

    memset(&files, 0, sizeof(files));
    memset(&dirs, 0, sizeof(dirs));
    prefix[0] = '\0';

    if (entry_prefix != NULL && entry_prefix[0] != '\0') {
        len = strlen(entry_prefix);
        if (len >= sizeof(raw_prefix)) {
            return ARC_EPATH;
        }

        memcpy(raw_prefix, entry_prefix, len + 1u);
        while (len > 0 &&
               (raw_prefix[len - 1] == '/' ||
                raw_prefix[len - 1] == '\\')) {
            raw_prefix[--len] = '\0';
        }

        if (len > 0) {
            rc = normalize_entry_path(raw_prefix, prefix, sizeof(prefix));
            if (rc != ARC_OK) {
                return rc;
            }
        }
    }

    if (prefix[0] != '\0') {
        rc = tree_list_add(&dirs, disk_dir, prefix);
        if (rc != ARC_OK) {
            tree_list_free(&files);
            tree_list_free(&dirs);
            return rc;
        }
    }

    rc = walk_tree(disk_dir, "", prefix, &files, &dirs);
    if (rc == ARC_OK) {
        rc = arc_pack(archive_path,
                      (const char *const *)files.srcs,
                      (const char *const *)files.names,
                      files.count);
    }
    if (rc == ARC_OK) {
        rc = append_dir_records(archive_path, dirs.names, dirs.count);
    }
    if (rc != ARC_OK) {
        remove(archive_path);
    }

    tree_list_free(&files);
    tree_list_free(&dirs);
    return rc;
}

int arc_list(const char *archive_path, FILE *out)
{
    FILE *arc = NULL;
    unsigned char hdr[ARC_HEADER_SIZE];
    unsigned int count;
    unsigned long long dir_offset;
    unsigned long long dir_size;
    unsigned char *dir_data = NULL;
    long end;
    size_t idx = 0;
    unsigned int i;
    int rc = ARC_OK;

    if (archive_path == NULL) {
        return ARC_EINVAL;
    }
    if (out == NULL) {
        out = stdout;
    }

    arc = fopen(archive_path, "rb");
    if (arc == NULL) {
        return ARC_EIO;
    }

    if (fread(hdr, 1, sizeof(hdr), arc) != sizeof(hdr)) {
        rc = ARC_EBADFMT;
        goto done;
    }
    if (hdr[0] != 'H' || hdr[1] != 'F' || hdr[2] != 'A' || hdr[3] != 'R' ||
        hdr[4] != 0x01 || hdr[5] != 0x00) {
        rc = ARC_EBADFMT;
        goto done;
    }

    count = get_u32le(hdr + 8);
    dir_offset = get_u64le(hdr + 12);
    dir_size = get_u64le(hdr + 20);

    if (fseek(arc, 0, SEEK_END) != 0) {
        rc = ARC_EIO;
        goto done;
    }
    end = ftell(arc);
    if (end < 0) {
        rc = ARC_EIO;
        goto done;
    }

    if (dir_offset < ARC_HEADER_SIZE ||
        dir_offset > (unsigned long long)end ||
        dir_size > (unsigned long long)end - dir_offset ||
        dir_size > 64ULL * 1024ULL * 1024ULL) {
        rc = ARC_EBADFMT;
        goto done;
    }

    if (dir_size > 0) {
        dir_data = (unsigned char *)malloc((size_t)dir_size);
        if (dir_data == NULL) {
            rc = ARC_ENOMEM;
            goto done;
        }
        if (fseek(arc, (long)dir_offset, SEEK_SET) != 0) {
            rc = ARC_EIO;
            goto done;
        }
        if (fread(dir_data, 1, (size_t)dir_size, arc) != (size_t)dir_size) {
            rc = ARC_EBADFMT;
            goto done;
        }
    }

    for (i = 0; i < count; i++) {
        unsigned int path_len;
        unsigned char type;
        unsigned char flags;
        unsigned long long orig_size;
        unsigned long long payload_size;
        unsigned long long payload_offset;
        char name[ARC_MAX_PATH];
        char norm[ARC_MAX_PATH];

        if (dir_size - idx < ARC_ENTRY_FIXED) {
            rc = ARC_EBADFMT;
            goto done;
        }

        path_len = get_u16le(dir_data + idx);
        type = dir_data[idx + 2];
        flags = dir_data[idx + 3];
        orig_size = get_u64le(dir_data + idx + 4);
        payload_size = get_u64le(dir_data + idx + 12);
        payload_offset = get_u64le(dir_data + idx + 20);
        idx += ARC_ENTRY_FIXED;

        if (path_len == 0 || path_len >= ARC_MAX_PATH ||
            dir_size - idx < path_len) {
            rc = ARC_EBADFMT;
            goto done;
        }
        if (flags != 0 || (type != 1 && type != 2)) {
            rc = ARC_EBADFMT;
            goto done;
        }

        if (type == 1) {
            if (payload_size < 16 ||
                payload_offset < ARC_HEADER_SIZE ||
                payload_offset > dir_offset ||
                payload_size > dir_offset - payload_offset) {
                rc = ARC_EBADFMT;
                goto done;
            }
        } else {
            if (payload_size != 0 || payload_offset != 0) {
                rc = ARC_EBADFMT;
                goto done;
            }
        }

        memcpy(name, dir_data + idx, path_len);
        name[path_len] = '\0';
        idx += path_len;

        rc = normalize_entry_path(name, norm, sizeof(norm));
        if (rc != ARC_OK) {
            goto done;
        }

        if (type == 2) {
            fprintf(out, "DIR  %s\n", norm);
        } else {
            fprintf(out, "FILE %10llu %s\n", orig_size, norm);
        }
    }

    rc = ARC_OK;

done:
    if (dir_data != NULL) {
        free(dir_data);
    }
    if (arc != NULL) {
        fclose(arc);
    }
    return rc;
}