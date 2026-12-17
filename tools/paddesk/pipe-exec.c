// SPDX-License-Identifier: GPL-3.0-or-later
// Run inside macOS. Check the exec completion mechanism used by Git without
// blocking on a read when the child inherits the wrong end of the pipe.
#include <errno.h>
#include <fcntl.h>
#include <spawn.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static int check_child(void) {
  struct stat inherited, duplicate, marked;
  if (fstat(101, &inherited) || !S_ISFIFO(inherited.st_mode)) return 11;
  if (fstat(102, &duplicate) || duplicate.st_dev != inherited.st_dev ||
      duplicate.st_ino != inherited.st_ino) return 12;
  if (fstat(100, &marked) == 0)
    return marked.st_dev == inherited.st_dev && marked.st_ino == inherited.st_ino ? 13 : 0;
  return errno == EBADF ? 0 : 14;
}

static int probe(char *path, int spawn) {
  char *args[] = {path, "child", NULL};
  pid_t pid;
  if (spawn) {
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions) ||
        posix_spawn_file_actions_adddup2(&actions, 100, 102) ||
        posix_spawn(&pid, path, &actions, NULL, args, environ)) return 21;
    posix_spawn_file_actions_destroy(&actions);
  } else {
    pid = fork();
    if (pid < 0) return 22;
    if (!pid) {
      if (dup2(100, 102) != -1) execv(path, args);
      _exit(23);
    }
  }
  int status;
  if (waitpid(pid, &status, 0) != pid || !WIFEXITED(status)) return 24;
  return WEXITSTATUS(status);
}

int main(int argc, char **argv) {
  if (argc == 2 && !strcmp(argv[1], "child")) return check_child();
  int pair[2];
  if (pipe(pair) || dup2(pair[1], 100) < 0 || dup2(pair[1], 101) < 0 ||
      fcntl(100, F_SETFD, FD_CLOEXEC) < 0) return 1;
  close(pair[1]);
  int forked = probe(argv[0], 0);
  int spawned = probe(argv[0], 1);
  printf("fork/exec=%d posix_spawn=%d (0: pass, 13: close-on-exec pipe leaked)\n",
         forked, spawned);
  return forked || spawned;
}
