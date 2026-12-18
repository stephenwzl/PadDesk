// SPDX-License-Identifier: GPL-3.0-or-later
#if defined(__ANDROID__)
#include "host_fd.h"

#include <cstring>

// Android NDK r28 bionic_systrace.o calls __open_2 for either tracefs
// mount. Its cached descriptor survives a guest spawn/exec in the same
// Linux process. CLOEXEC_DEFAULT can close a low slot, after which bionic
// writes thread trace events into the next guest file to reuse it.
extern "C" int __real___open_2(const char*, int);
extern "C" int __wrap___open_2(const char* path, int flags) {
  int fd = __real___open_2(path, flags);
  if (fd >= 0 && (!strcmp(path, "/sys/kernel/tracing/trace_marker") ||
                  !strcmp(path, "/sys/kernel/debug/tracing/trace_marker")))
    return idroid::keep_host_fd(fd);
  return fd;
}
#endif
