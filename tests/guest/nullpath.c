// SPDX-License-Identifier: GPL-3.0-or-later

// xip calls statfs(NULL, ...) while opening an archive. Exercise the common
// path resolver, the stat fast path, and valid calls after the failed probes.
#include <errno.h>
#include <stdio.h>
#include <sys/mount.h>
#include <sys/stat.h>
#include <unistd.h>

int main(void) {
  struct statfs fs;
  struct stat st;
  const char *volatile missing = NULL;
  if (statfs(missing, &fs) != -1 || errno != EFAULT) return 1;
  if (stat(missing, &st) != -1 || errno != EFAULT) return 2;
  if (access(missing, F_OK) != -1 || errno != EFAULT) return 3;
  if (stat("", &st) != -1 || errno != ENOENT) return 4;
  if (statfs("/", &fs) || stat("/", &st) || access("/", F_OK)) return 5;
  puts("done");
  return 0;
}
