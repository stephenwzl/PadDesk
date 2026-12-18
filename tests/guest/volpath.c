// SPDX-License-Identifier: GPL-3.0-or-later

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/attr.h>
#include <sys/fsgetpath.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

static const char* read_path(const unsigned char* buf, uint32_t len, size_t off,
                             size_t fixed_end, size_t* start) {
  attrreference_t ref;
  memcpy(&ref, buf + off, sizeof ref);
  if (ref.attr_dataoffset < 0 || ref.attr_length < 2) return NULL;
  *start = off + (size_t)ref.attr_dataoffset;
  if (*start < fixed_end || *start > len || ref.attr_length > len - *start) return NULL;
  const char* path = (const char*)buf + *start;
  if (path[0] != '/' || memchr(path, '\0', ref.attr_length) != path + ref.attr_length - 1)
    return NULL;
  return path;
}

static int check(const char* path, int fd, attrgroup_t common) {
  struct attrlist request = {0};
  request.bitmapcount = ATTR_BIT_MAP_COUNT;
  request.commonattr = ATTR_CMN_RETURNED_ATTRS | common;
  request.forkattr = ATTR_CMNEXT_NOFIRMLINKPATH;
  unsigned char buf[4096];
  memset(buf, 0xaa, sizeof buf);
  int rc = fd < 0 ? getattrlist(path, &request, buf, sizeof buf, FSOPT_ATTR_CMN_EXTENDED)
                  : fgetattrlist(fd, &request, buf, sizeof buf, FSOPT_ATTR_CMN_EXTENDED);
  const char* call = fd < 0 ? "getattrlist" : "fgetattrlist";
  if (rc != 0) {
    perror(call);
    return 1;
  }

  uint32_t len;
  attribute_set_t returned;
  const size_t first = sizeof len + sizeof returned;
  const size_t fixed_end = first + (common ? 2 : 1) * sizeof(attrreference_t);
  memcpy(&len, buf, sizeof len);
  if (len < fixed_end || len > sizeof buf) {
    printf("%s %s: invalid record size %u\n", call, path, len);
    return 1;
  }
  memcpy(&returned, buf + sizeof len, sizeof returned);
  if (returned.commonattr != request.commonattr || returned.forkattr != request.forkattr) {
    printf("%s %s: unexpected returned bits common %#x fork %#x\n", call, path,
           returned.commonattr, returned.forkattr);
    return 1;
  }

  size_t full_start = 0, nofirmlink_start;
  const char* full = common ? read_path(buf, len, first, fixed_end, &full_start) : NULL;
  size_t nofirmlink_off = first + (common ? sizeof(attrreference_t) : 0);
  const char* nofirmlink = read_path(buf, len, nofirmlink_off, fixed_end, &nofirmlink_start);
  if (!nofirmlink || (common && (!full || full_start + strlen(full) + 1 > nofirmlink_start))) {
    printf("%s %s: invalid path references\n", call, path);
    return 1;
  }
  if (strcmp(path, "/") == 0) {
    if (strcmp(nofirmlink, "/") == 0) return 0;
  } else {
    size_t size = strlen(nofirmlink);
    // A native macOS Data volume can supply the physical path, while the
    // guest can use the logical path. Both should name the temporary directory.
    if (full && size >= 4 && strcmp(nofirmlink + size - 4, "/tmp") == 0 &&
        strlen(full) >= 4 && strcmp(full + strlen(full) - 4, "/tmp") == 0) return 0;
  }
  printf("%s %s: unexpected path '%s'\n", call, path, nofirmlink);
  return 1;
}

// Finder climbs from the home directory to /Users and then to its parent.
// On a Mac, statfs identifies the backing volume. File references follow
// the visible tree, where that parent resolves to "/" on the same device.
static int check_users_parent(void) {
  if (access("/System/Volumes/Data", F_OK)) return 0;
  struct stat root, users;
  struct statfs backing;
  struct attrlist al = {.bitmapcount = ATTR_BIT_MAP_COUNT,
                        .commonattr = ATTR_CMN_DEVID | ATTR_CMN_FSID | ATTR_CMN_PARENTID,
                        .forkattr = ATTR_CMNEXT_REALDEVID | ATTR_CMNEXT_REALFSID};
  struct __attribute__((packed)) {
    uint32_t len;
    dev_t dev;
    fsid_t fs;
    uint64_t parent;
    dev_t real_dev;
    fsid_t real_fs;
  } r = {0};
  if (stat("/", &root) || stat("/Users", &users) || statfs("/Users", &backing) ||
      getattrlist("/Users", &al, &r, sizeof r, FSOPT_ATTR_CMN_EXTENDED)) {
    perror("Mac /Users attributes");
    return 1;
  }
  fsid_t fs = r.fs;
  char parent[1024];
  if (r.len != sizeof r || root.st_dev != users.st_dev || users.st_dev != r.dev ||
      fs.val[0] != r.dev || root.st_ino != r.parent ||
      fsgetpath(parent, sizeof parent, &fs, r.parent) <= 0 || strcmp(parent, "/")) {
    puts("Mac /Users parent must resolve to / on the visible file device");
    return 1;
  }
  if (strcmp(backing.f_mntonname, "/System/Volumes/Data") || r.real_dev != backing.f_fsid.val[0] ||
      memcmp(&r.real_fs, &backing.f_fsid, sizeof r.real_fs)) {
    puts("Mac /Users real device must identify the Data volume");
    return 1;
  }
  return 0;
}

int main(void) {
  const char* tmp = "/private/tmp";
  int fd = open(tmp, O_RDONLY | O_DIRECTORY);
  if (fd < 0) {
    perror(tmp);
    return 1;
  }
  int failed = check("/", -1, 0);
  failed |= check(tmp, -1, ATTR_CMN_FULLPATH);
  failed |= check(tmp, fd, ATTR_CMN_FULLPATH);
  close(fd);
  failed |= check_users_parent();
  if (failed) return 1;
  puts("done");
  return 0;
}
