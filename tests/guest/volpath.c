// SPDX-License-Identifier: GPL-3.0-or-later

#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/attr.h>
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
  if (failed) return 1;
  puts("done");
  return 0;
}
