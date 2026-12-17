// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "fileport.h"
#include "kevent.h"
#include "log.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdlib>

namespace idroid::proc {

// The v0.9 loader maps a new guest image in the existing Linux process.
// Git waits for EOF on an error pipe to learn that exec succeeded. Without
// an actual Linux exec, its helper keeps the write end and waits for input.
// Run after spawn file actions so dup2 and explicit inheritance take effect.
// Limit cleanup to pipes: the loader also owns CLOEXEC files and sockets.
inline void close_exec_pipes() {
  auto check = [](int fd) {
    if (fd == kLogFd) return;
    int flags = fcntl(fd, F_GETFD);
    if (flags < 0 || !(flags & FD_CLOEXEC)) return;
    struct stat st;
    if (fstat(fd, &st) || !S_ISFIFO(st.st_mode)) return;
    kevent::fd_gone(fd);
    close(fd);
  };
  DIR* dir = opendir("/proc/self/fd");
  if (!dir) {
    for (int fd = 0; fd < fileport::kPrivate; ++fd) check(fd);
    return;
  }
  while (dirent* ent = readdir(dir)) {
    if (ent->d_name[0] == '.') continue;
    int fd = atoi(ent->d_name);
    if (fd >= 0 && fd < fileport::kPrivate && fd != dirfd(dir)) check(fd);
  }
  closedir(dir);
}

}  // namespace idroid::proc
