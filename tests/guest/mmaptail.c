// SPDX-License-Identifier: GPL-3.0-or-later
// A private mapping includes zero fill through the last guest page even
// when EOF falls on a smaller host page boundary (e.g. a Swift module).
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

static int check(int fd, off_t offset, size_t bytes, size_t page) {
  const off_t end = offset + bytes;
  if (ftruncate(fd, end) || pwrite(fd, "x", 1, end - 1) != 1) return 1;
  const size_t len = (bytes + page - 1) & ~(page - 1);
  unsigned char* p = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, offset);
  if (p == MAP_FAILED || p[bytes - 1] != 'x') return 2;
  for (size_t i = bytes; i < len; i++)
    if (p[i] != 0) return 3;
  p[len - 1] = 'z';
  if (munmap(p, len)) return 4;
  struct stat st;
  char last;
  if (fstat(fd, &st) || st.st_size != end || pread(fd, &last, 1, end - 1) != 1 || last != 'x') return 5;
  return 0;
}

int main(void) {
  char path[] = "/tmp/mmaptail.XXXXXX";
  int fd = mkstemp(path);
  if (fd < 0 || unlink(path)) return 1;
  const size_t page = (size_t)getpagesize();
  size_t sizes[] = {0x13000, 1, 4096, 4097, 8192, 12288, page - 1, page, page + 4096};
  for (size_t i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
    int error = check(fd, i ? (off_t)page : 0, sizes[i], page);
    if (error) {
      printf("size %zu failed at %d\n", sizes[i], error);
      return 1;
    }
  }
  close(fd);
  puts("done");
  return 0;
}
