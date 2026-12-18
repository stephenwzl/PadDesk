// SPDX-License-Identifier: GPL-3.0-or-later
// Run as a standalone Android process in a writable scratch directory.
// Warm bionic's trace descriptor, mimic spawn's low-FD cleanup, then
// reuse those slots. A second pthread_create must leave the file empty.
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

static void* noop(void*) { return nullptr; }

static int thread() {
  pthread_t th;
  return pthread_create(&th, nullptr, noop, nullptr) || pthread_join(th, nullptr);
}

int main() {
  if (thread()) return 1;
  for (int fd = 3; fd < 1024; ++fd) close(fd);
  char path[] = "pad-trace-test-XXXXXX";
  int file = mkstemp(path);
  if (file < 0 || unlink(path)) return 2;
  for (int i = 0; i < 32; ++i)
    if (dup(file) < 0) return 3;
  if (thread()) return 4;
  struct stat st = {};
  if (fstat(file, &st)) return 5;
  printf("bytes written to new guest file: %lld\n", (long long)st.st_size);
  return st.st_size ? 6 : 0;
}
