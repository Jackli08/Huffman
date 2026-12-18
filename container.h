#ifndef CONTAINER_H
#define CONTAINER_H

#include <stddef.h>
#include <stdio.h>

#define ARC_OK        0
#define ARC_EINVAL  (-1)
#define ARC_EIO     (-2)
#define ARC_EBADFMT (-3)
#define ARC_ENOMEM  (-4)
#define ARC_EPATH   (-5)

int arc_pack(const char *archive_path,
             const char *const *src_paths,
             const char *const *entry_paths,
             size_t count);

int arc_extract(const char *archive_path, const char *out_dir);

int arc_pack_tree(const char *archive_path,
                  const char *disk_dir,
                  const char *entry_prefix);

int arc_list(const char *archive_path, FILE *out);
#endif