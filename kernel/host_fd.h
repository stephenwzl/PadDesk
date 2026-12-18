// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cerrno>
#include <fcntl.h>
#include <unistd.h>

#include "fileport.h"

namespace idroid {

// Cached host descriptors outlive guest exec. Consume the original on
// both paths so a failed relocation can never cache a guest slot.
inline int keep_host_fd(int fd) {
  if (fd < 0 || fd >= fileport::kPrivate) return fd;
  int high = fcntl(fd, F_DUPFD_CLOEXEC, fileport::kPrivate);
  int error = errno;
  close(fd);
  errno = error;
  return high;
}

}  // namespace idroid
