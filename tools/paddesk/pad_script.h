// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <string_view>
#include <unistd.h>

#include "path.h"

namespace idroid::pad {

// Handle #! before asking the in-process Mach-O loader to map the image.
// Keep the script spelling in argv, including when a PATH symlink was used.
// Interpreter lookup stays in the guest and requires execute permission.
inline bool scripts(char* name, size_t capacity, int& argc, char**& argv) {
  for (int depth = 0; depth <= 4; ++depth) {
    char host[path::kMax];
    if (path::resolve(name, true, host)) return false;
    int fd = open(host, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
    if (fd < 0) return false;
    char line[512];
    auto n = read(fd, line, sizeof line);
    close(fd);
    if (n < 2 || line[0] != '#' || line[1] != '!') return true;
    std::string_view text(line + 2, n - 2);
    size_t end = text.find_first_of("\r\n");
    if (depth == 4 || end == text.npos) return false;
    text = text.substr(0, end);
    size_t start = text.find_first_not_of(" \t");
    if (start == text.npos || text[start] != '/' || text.find('\0') != text.npos) return false;
    text = text.substr(start, text.find_last_not_of(" \t") - start + 1);
    size_t sep = text.find_first_of(" \t");
    const auto interpreter = text.substr(0, sep);
    if (interpreter.size() >= capacity) return false;
    auto** args = static_cast<char**>(calloc(argc + 4, sizeof(char*)));
    if (!args) return false;
    int k = 0;
    args[k++] = strndup(interpreter.data(), interpreter.size());
    if (!args[0] || path::resolve(args[0], true, host) || access(host, X_OK)) return false;
    if (sep != text.npos) {
      auto option = text.substr(text.find_first_not_of(" \t", sep));
      args[k++] = strndup(option.data(), option.size());
      if (!args[k - 1]) return false;
    }
    args[k++] = strdup(name);
    if (!args[k - 1]) return false;
    for (int j = 1; j < argc; ++j) args[k++] = argv[j];
    if (argc) free(argv[0]);
    free(argv);
    argc = k;
    argv = args;
    strcpy(name, argv[0]);
  }
  return false;
}

}  // namespace idroid::pad
