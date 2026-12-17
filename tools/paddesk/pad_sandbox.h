// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace idroid::pad {
// Starts in a freshly spawned sandbox-exec process. The state survives
// guest exec (in place) and is inherited by its fork/spawn descendants.
bool enter(const char* previous, const char* executable, int argc, char** argv, char** envp);
bool restricted();
bool deny_write(const char* host_path);
bool deny_write_fd(int fd);
bool deny_open(const char* host_path, int flags);
}  // namespace idroid::pad
