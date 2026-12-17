// SPDX-License-Identifier: GPL-3.0-or-later

// EVFILT_PROC in Darwin sys/event.h: status and detail can be requested
// independently. Hold the child until the watch is installed.
#include "abi.h"
#include <sys/event.h>
#include <stdint.h>

static void observe(const char* key, uint32_t mask, int by_signal) {
  int gate[2], queue = kqueue();
  if (queue < 0 || pipe(gate)) _exit(1);
  pid_t pid = fork();
  if (pid < 0) _exit(2);
  if (!pid) {
    close(gate[1]);
    char byte;
    read(gate[0], &byte, 1);
    _exit(37);
  }
  close(gate[0]);
  struct kevent ev;
  EV_SET(&ev, pid, EVFILT_PROC, EV_ADD | EV_CLEAR, mask, 0, NULL);
  if (kevent(queue, &ev, 1, NULL, 0, NULL)) _exit(3);
  if (by_signal && kill(pid, SIGTERM)) _exit(4);
  struct timespec timeout = {5, 0};
  if (!by_signal) close(gate[1]);
  int n = kevent(queue, NULL, 0, &ev, 1, &timeout);
  if (by_signal) close(gate[1]);
  int status = 0;
  if (waitpid(pid, &status, 0) != pid) _exit(5);
  REC(key, "events %d notes %#x eof %d oneshot %d data %ld status %d", n, ev.fflags,
      !!(ev.flags & EV_EOF), !!(ev.flags & EV_ONESHOT), (long)ev.data, status);
  close(queue);
}

int main(void) {
  observe("exit", NOTE_EXIT, 0);
  observe("status", NOTE_EXITSTATUS, 0);
  observe("both", NOTE_EXIT | NOTE_EXITSTATUS, 0);
  observe("detail", NOTE_EXIT_DETAIL, 0);
  observe("terminated", NOTE_EXIT | NOTE_EXITSTATUS | NOTE_EXIT_DETAIL, 1);
  ABI_END();
  return 0;
}
