// SPDX-License-Identifier: GPL-3.0-or-later

// A launcher redirects stdout to the slave allocated by the IDE. An append
// open must keep the descriptor flags and deliver the bytes to the master.
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

int main(void) {
  int master = posix_openpt(O_RDWR | O_NOCTTY);
  if (master < 0 || grantpt(master) || unlockpt(master)) return 1;
  const char* name = ptsname(master);
  if (!name) return 2;
  int fd = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK | O_APPEND | O_CREAT | O_CLOEXEC, 0666);
  if (fd < 0) { perror("open slave"); return 3; }
  int flags = fcntl(fd, F_GETFL);
  int mask = O_ACCMODE | O_APPEND | O_NONBLOCK;
  if ((flags & mask) != (O_RDWR | O_APPEND | O_NONBLOCK) || fcntl(fd, F_GETFD) != FD_CLOEXEC) return 4;
  char path[1024];
  if (fcntl(fd, F_GETPATH, path) || strcmp(path, name)) return 5;
  struct stat byname, byfd;
  if (stat(name, &byname) || fstat(fd, &byfd) || !S_ISCHR(byfd.st_mode) ||
      byname.st_dev != byfd.st_dev || byname.st_ino != byfd.st_ino) return 6;
  if (write(fd, "P", 1) != 1) return 7;
  struct pollfd event = {master, POLLIN, 0};
  char ch;
  if (poll(&event, 1, 2000) != 1 || read(master, &ch, 1) != 1 || ch != 'P') return 8;
  close(fd);
  struct iovec iov = {&ch, 1};
  if (poll(&event, 1, 2000) != 1 || read(master, &ch, 1) != 0 || readv(master, &iov, 1) != 0) return 9;
  close(master);
  puts("done");
  return 0;
}
