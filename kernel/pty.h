// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace idroid::pty {

// Only the numeric slave names returned by TIOCPTYGNAME. In particular
// /dev/fd, the master and other host devices aren't guest PTY paths.
inline bool slave(const char* path) {
  if (!path || strncmp(path, "/dev/pts/", 9) || !path[9]) return false;
  for (auto p = path + 9; *p; ++p)
    if (*p < '0' || *p > '9') return false;
  return true;
}

// Linux returns EIO when the last slave goes away. Darwin reports EOF
// to the master. Preserve EIO for other devices and live terminals.
inline bool hung_up_master(int fd) {
  unsigned number;
  pollfd p{fd, POLLIN, 0};
  bool eof = poll(&p, 1, 0) == 1 && (p.revents & POLLHUP) &&
             ioctl(fd, TIOCGPTN, &number) == 0;
  errno = EIO;
  return eof;
}

// xpcproxy opens the console with O_RDWR | O_CREAT | O_APPEND. On Android
// devpts an append open can fail with EACCES even on the app's own PTY.
// Terminals have no file offset. Set the status flag on the opened slave
// so F_GETFL still reports it. Leave ordinary files' atomic append intact.
inline int open_slave(const char* name, int flags, mode_t mode) {
  int fd = open(name, flags & ~O_APPEND, mode);
  if (fd < 0 || !(flags & O_APPEND) || (flags & O_PATH)) return fd;
  int status = fcntl(fd, F_GETFL);
  if (status >= 0 && fcntl(fd, F_SETFL, status | O_APPEND) == 0) return fd;
  int error = errno;
  close(fd);
  errno = error;
  return -1;
}

}  // namespace idroid::pty
