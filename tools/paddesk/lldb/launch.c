// SPDX-License-Identifier: GPL-3.0-or-later
// Start only the developer's instrumented build. A socketpair is private to
// the two children of this launch, with no file, listening port or PID attach.
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv) {
  if (argc < 3) {
    fprintf(stderr, "usage: launch /path/to/lldb /path/to/debug-build [lldb options]\n");
    return 2;
  }
  int pair[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, pair)) { perror("socketpair"); return 1; }
  pid_t child = fork();
  if (child == -1) { perror("fork"); return 1; }
  if (!child) {
    close(pair[0]);
    char fd[24];
    snprintf(fd, sizeof(fd), "%d", pair[1]);
    setenv("PADDEBUG_FD", fd, 1);
    execl(argv[2], argv[2], (char *)NULL);
    perror("exec debug build");
    _exit(1);
  }
  close(pair[1]);
  intptr_t slide;
  if (recv(pair[0], &slide, sizeof(slide), MSG_WAITALL) != sizeof(slide)) {
    fprintf(stderr, "App exited before first Swift statement\n");
    return 1;
  }
  char connection[128], load[512];
  const char *name = strrchr(argv[2], '/');
  name = name ? name + 1 : argv[2];
  if (strspn(name, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ_.-") != strlen(name)
      || strlen(name) > 240) return 2;
  snprintf(connection, sizeof(connection), "process connect -p gdb-remote fd://%d", pair[0]);
  snprintf(load, sizeof(load), "target modules load -f %s -s 0x%llx", name, (unsigned long long)slide);
  char **args = calloc(argc + 10, sizeof(char *));
  if (!args) return 1;
  int n = 0;
  args[n++] = argv[1];
  args[n++] = "--no-lldbinit";
  args[n++] = "-o"; args[n++] = connection;
  args[n++] = "-o"; args[n++] = load;
  for (int i = 3; i < argc; ++i) args[n++] = argv[i];
  args[n++] = "--";
  args[n++] = argv[2];
  execv(argv[1], args);
  perror("exec lldb");
  return 1;
}
