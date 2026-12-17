// SPDX-License-Identifier: GPL-3.0-or-later
// PadDesk command restrictions for the two default offline Codex profiles.
// Parameter names and policy shapes: openai/codex rust-v0.172.0,
// codex-rs/sandboxing/src/seatbelt.rs. No guest SBPL interpreter is present.
#include "pad_sandbox.h"

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <linux/filter.h>
#include <linux/landlock.h>
#include <linux/seccomp.h>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

#include "log.h"
#include "path.h"

namespace idroid::pad {
namespace {
using Text = std::string_view;
struct Rules {
  std::vector<std::string> writable;
  std::vector<std::string> excluded;
  std::vector<std::string> anchors;
};
const Rules* active;

bool below(Text name, Text base) {
  return name == base || (name.starts_with(base) && name.size() > base.size() && name[base.size()] == '/');
}

bool digits(Text s) {
  return !s.empty() && s.find_first_not_of("0123456789") == Text::npos;
}

// Only resolved, absolute guest directories can confer write authority.
// Exclusions apply to both existing entries and first-time creation.
bool parse(Rules& rules, Text policy, int argc, char** argv) {
  if (policy.find("(deny default)") == Text::npos ||
      policy.find("(allow file-read*)") == Text::npos ||
      policy.find("(deny system-fcntl (fcntl-command 80 110))") == Text::npos ||
      policy.find("(deny file-read* (regex") != Text::npos ||
      policy.find("(allow network-outbound") != Text::npos) return false;
  std::set<Text> keys;
  int i = 3;
  for (; i < argc && strcmp(argv[i], "--"); ++i) {
    Text arg(argv[i]);
    auto eq = arg.find('=');
    if (!arg.starts_with("-D") || eq == Text::npos || !arg.substr(eq + 1).starts_with("/")) return false;
    Text key = arg.substr(2, eq - 2);
    std::string token = "(param \"" + std::string(key) + "\")";
    if (policy.find(token) == Text::npos || !keys.insert(key).second) return false;
    char host[path::kMax];
    if (path::resolve(argv[i] + eq + 1, true, host) || !below(host, path::root())) return false;
    if (key.starts_with("PROTECTED_ANCESTOR_") && digits(key.substr(strlen("PROTECTED_ANCESTOR_")))) {
      if (policy.find("(literal " + token + ")") == Text::npos) return false;
      rules.anchors.emplace_back(host);
      continue;
    }
    if (!key.starts_with("WRITABLE_ROOT_")) return false;
    key.remove_prefix(strlen("WRITABLE_ROOT_"));
    auto pos = key.find("_EXCLUDED_");
    if (!digits(key.substr(0, pos))) return false;
    if (pos != Text::npos) {
      Text suffix = key.substr(pos + strlen("_EXCLUDED_"));
      if (suffix.ends_with("_RESOLVED")) suffix.remove_suffix(strlen("_RESOLVED"));
      if (!digits(suffix) || policy.find("(require-not (subpath " + token + "))") == Text::npos)
        return false;
      rules.excluded.emplace_back(std::string(path::root()) + (argv[i] + eq + 1));
      rules.excluded.emplace_back(host);
    } else {
      if (policy.find("(subpath " + token + ")") == Text::npos ||
          policy.find("(require-not (subpath " + token + "))") != Text::npos) return false;
      rules.writable.emplace_back(host);
    }
  }
  // A missing definition must not silently drop a protected path.
  constexpr Text marker = "(param \"";
  for (size_t offset = 0; (offset = policy.find(marker, offset)) != Text::npos;) {
    offset += marker.size();
    auto end = policy.find('"', offset);
    if (end == Text::npos || !keys.contains(policy.substr(offset, end - offset))) return false;
  }
  return i + 1 < argc && (policy.find("(allow file-write*") != Text::npos) == !rules.writable.empty();
}

constexpr uint64_t kRead = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_READ_DIR;
constexpr uint64_t kWrite = LANDLOCK_ACCESS_FS_WRITE_FILE | LANDLOCK_ACCESS_FS_TRUNCATE |
    LANDLOCK_ACCESS_FS_REMOVE_DIR | LANDLOCK_ACCESS_FS_REMOVE_FILE | LANDLOCK_ACCESS_FS_MAKE_CHAR |
    LANDLOCK_ACCESS_FS_MAKE_DIR | LANDLOCK_ACCESS_FS_MAKE_REG | LANDLOCK_ACCESS_FS_MAKE_SOCK |
    LANDLOCK_ACCESS_FS_MAKE_FIFO | LANDLOCK_ACCESS_FS_MAKE_BLOCK | LANDLOCK_ACCESS_FS_MAKE_SYM |
    LANDLOCK_ACCESS_FS_REFER;
constexpr uint64_t kFile = LANDLOCK_ACCESS_FS_READ_FILE | LANDLOCK_ACCESS_FS_WRITE_FILE |
    LANDLOCK_ACCESS_FS_TRUNCATE;

bool grant(int set, const char* host, uint64_t rights, bool optional = false) {
  int fd = open(host, O_PATH | O_CLOEXEC | O_NOFOLLOW);
  if (fd < 0) return optional && errno == ENOENT;
  struct stat st;
  bool ok = fstat(fd, &st) == 0 && !S_ISLNK(st.st_mode);
  if (ok) {
    landlock_path_beneath_attr attr{S_ISDIR(st.st_mode) ? rights : rights & kFile, fd};
    ok = syscall(SYS_landlock_add_rule, set, LANDLOCK_RULE_PATH_BENEATH, &attr, 0) == 0;
  }
  close(fd);
  return ok;
}

bool configure(int set, const Rules& rules) {
  const std::string root(path::root());
  const std::string cwd = root + path::cwd();
  const std::string users = root + "/Users";
  // Keep commands in a project below a user directory. Do not give a
  // command the whole home tree, including the CLI's own sign-in state.
  if (!cwd.starts_with(users + "/")) return false;
  auto home_end = cwd.find('/', users.size() + 1);
  if (home_end == std::string::npos) return false;
  std::string home = cwd.substr(0, home_end);
  auto group_end = cwd.find('/', home_end + 1);
  std::string group = cwd.substr(0, group_end);
  // dyld opens "/" on every exec. Directory enumeration alone conveys
  // no access to the contents of files under the user's home.
  if (!grant(set, root.c_str(), LANDLOCK_ACCESS_FS_READ_DIR)) return false;
  for (auto reserved : {"/.codex", "/.ssh", "/.aws", "/.gnupg", "/.local", "/Library"})
    if (group == home + reserved) return false;
  for (auto dir : {"/bin", "/usr", "/sbin", "/System", "/Library", "/Applications",
                   "/private/etc", "/private/tmp", "/private/var/db", "/private/var/run"})
    if (!grant(set, (root + dir).c_str(), kRead, true)) return false;
  // Memory ports used by libdispatch have ikernel-owned backing files
  // outside the guest root. Forked processes inspect their own maps.
  if (!grant(set, path::shm_dir(), kRead | kWrite) ||
      !grant(set, "/proc", kRead) ||
      !grant(set, (home + "/.local").c_str(), kRead, true) ||
      !grant(set, (home + "/.zprofile").c_str(), kRead, true) ||
      !grant(set, group.c_str(), kRead) ||
      !grant(set, "/dev/null", kFile) ||
      !grant(set, "/dev/urandom", kRead, true) ||
      !grant(set, "/dev/random", kRead, true)) return false;
  for (const auto& dir : rules.writable) {
    if (!below(dir, group) && dir != root + "/private/tmp" &&
        !(dir.starts_with(root + "/private/var/folders/") && dir.ends_with("/T"))) return false;
    if (!grant(set, dir.c_str(), kRead | kWrite)) return false;
  }
  return true;
}

// Landlock also blocks TCP bind/connect. Reject new Internet sockets at
// creation so UDP is covered too. The parent CLI keeps its network access.
bool restrict_sockets() {
  sock_filter f[] = {
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, nr)),
    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, SYS_socket, 0, 3),
    BPF_STMT(BPF_LD | BPF_W | BPF_ABS, offsetof(seccomp_data, args[0])),
    BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K, AF_UNIX, 1, 0),
    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ERRNO | EPERM),
    BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW),
  };
  sock_fprog prog{sizeof f / sizeof f[0], f};
  return syscall(SYS_seccomp, SECCOMP_SET_MODE_FILTER, SECCOMP_FILTER_FLAG_TSYNC, &prog) == 0;
}
}  // namespace

bool enter(const char* previous, const char* executable, int argc, char** argv, char** envp) {
  if (Text(executable) != "/usr/bin/sandbox-exec") return true;
  Text policy = argc >= 3 && !strcmp(argv[1], "-p") ? argv[2] : "";
  bool codex = Text(previous).ends_with("/codex") ||
      policy.find("(deny system-fcntl (fcntl-command 80 110))") != Text::npos;
  for (char** p = envp; p && *p; ++p)
    if (Text(*p) == "CODEX_SANDBOX=seatbelt") codex = true;
  if (!codex) return true;
  if (active) return false;
  auto rules = std::make_unique<Rules>();
  if (!parse(*rules, policy, argc, argv)) {
    logf("PadDesk: unsupported command profile (argc %d)", argc);
    return false;
  }
  landlock_ruleset_attr attr{};
  attr.handled_access_fs = kWrite | kRead;
  attr.handled_access_net = LANDLOCK_ACCESS_NET_BIND_TCP | LANDLOCK_ACCESS_NET_CONNECT_TCP;
  attr.scoped = LANDLOCK_SCOPE_ABSTRACT_UNIX_SOCKET | LANDLOCK_SCOPE_SIGNAL;
  int set = syscall(SYS_landlock_create_ruleset, &attr, sizeof attr, 0);
  if (set < 0 || !configure(set, *rules) || syscall(SYS_landlock_restrict_self, set, 0) ||
      !restrict_sockets()) {
    logf("PadDesk: failed to restrict command (set %d errno %d)", set, errno);
    if (set >= 0) close(set);
    return false;
  }
  close(set);
  active = rules.release();
  logf("PadDesk: command restricted (%zu writable roots, %zu exclusions)",
       active->writable.size(), active->excluded.size());
  return true;
}

bool restricted() { return active != nullptr; }

bool deny_write(const char* host_path) {
  if (!active) return false;
  if (!host_path) return true;
  Text name(host_path);
  if (name == "/dev/null") return false;
  for (const auto& p : active->excluded)
    if (below(name, p)) return true;
  for (const auto& p : active->anchors)
    if (name == p) return true;
  bool writable = false;
  for (const auto& dir : active->writable) {
    if (name == dir) return true;
    if (!below(name, dir)) continue;
    auto tail = name.substr(dir.size() + 1);
    for (auto reserved : {".git", ".codex", ".agents", ".aws"})
      if (below(tail, reserved)) return true;
    writable = true;
  }
  return !writable;
}

bool deny_write_fd(int fd) {
  if (!active) return false;
  char name[64], target[path::kMax];
  snprintf(name, sizeof name, "/proc/self/fd/%d", fd);
  ssize_t n = readlink(name, target, sizeof target - 1);
  if (n <= 0 || n >= static_cast<ssize_t>(sizeof target - 1)) return true;
  target[n] = 0;
  return deny_write(target);
}

bool deny_open(const char* host_path, int flags) {
  return active && ((flags & O_ACCMODE) != O_RDONLY || (flags & (O_CREAT | O_TRUNC | O_APPEND))) &&
         deny_write(host_path);
}
}  // namespace idroid::pad
