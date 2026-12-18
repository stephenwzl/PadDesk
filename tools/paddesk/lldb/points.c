// SPDX-License-Identifier: GPL-3.0-or-later
// Main-thread source stops for an opt-in Swift debug build. Only a private
// inherited socketpair and read-only inspection of this process. No code
// patching, register writes, arbitrary process attachment or shell commands.
// Packet format: GDB Remote Serial Protocol and LLDB's gdb-remote extensions.
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <mach-o/dyld.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

struct snapshot {
  uint64_t x[31], sp, pc, flags;
  uint32_t fpcr, fpsr;
  uint64_t link;
  uint8_t simd[32][16];
};
_Static_assert(sizeof(struct snapshot) == 800, "hook.S layout");

static int channel = -1;
static bool started, step, no_ack;
static uint64_t stops[256];
static char in[8192], out[16384];
static const char digits[] = "0123456789abcdef";

static void disconnect(void) {
  close(channel);
  channel = -1;
}

static bool send_all(const void *p, size_t size) {
  while (size) {
    ssize_t n = write(channel, p, size);
    if (n < 0 && errno == EINTR) continue;
    if (n <= 0) return false;
    size -= (size_t)n;
    p = (const char *)p + n;
  }
  return true;
}

static int byte(void) {
  unsigned char b;
  ssize_t n;
  do { n = read(channel, &b, 1); } while (n < 0 && errno == EINTR);
  return n == 1 ? b : -1;
}

static bool packet(const char *s) {
  unsigned char sum = 0;
  size_t n = strlen(s);
  for (size_t i = 0; i < n; i++) sum += s[i];
  char tail[] = {'#', digits[sum >> 4], digits[sum & 15]};
  return send_all("$", 1) && send_all(s, n) && send_all(tail, 3);
}

static bool receive(void) {
  int c;
  do { c = byte(); } while (c >= 0 && c != '$');
  if (c < 0) return false;
  unsigned char sum = 0;
  size_t n = 0;
  while ((c = byte()) != '#') {
    if (c < 0 || n + 1 >= sizeof(in)) return false;
    sum += c;
    in[n++] = (char)c;
  }
  if (byte() != digits[sum >> 4] || byte() != digits[sum & 15]) return false;
  in[n] = 0;
  return no_ack || send_all("+", 1);
}

static void hex(const void *p, size_t size) {
  const unsigned char *bytes = p;
  for (size_t i = 0; i < size; i++) {
    out[2*i] = digits[bytes[i] >> 4];
    out[2*i+1] = digits[bytes[i] & 15];
  }
  out[2*size] = 0;
}

static void read_memory(void) {
  unsigned long long address, length;
  // The pinned PadDesk kernel supports the out-of-line self read.
  vm_offset_t data = 0;
  mach_msg_type_number_t got = 0;
  if (sscanf(in, "m%llx,%llx", &address, &length) != 2 || !length || length > 4096 ||
      mach_vm_read(mach_task_self(), address, length, &data, &got) != KERN_SUCCESS) {
    strcpy(out, "E01");
    return;
  }
  if (got == length) hex((const void *)data, got);
  else strcpy(out, "E01");
  mach_vm_deallocate(mach_task_self(), data, got);
}

static void breakpoint(void) {
  unsigned long long address;
  if (sscanf(in+3, "%llx", &address) != 1 || !address) {
    strcpy(out, "E01");
    return;
  }
  uint64_t *free_slot = NULL;
  for (size_t i = 0; i < sizeof(stops)/sizeof(stops[0]); ++i) {
    if (stops[i] == address) {
      if (*in == 'z') stops[i] = 0;
      strcpy(out, "OK");
      return;
    }
    if (!stops[i]) free_slot = &stops[i];
  }
  if (free_slot && *in == 'Z') *free_slot = address;
  strcpy(out, free_slot || *in == 'z' ? "OK" : "E01");
}

static void done(void) {
  if (channel >= 0) packet("W00");
}

static bool begin(void) {
  started = true;
  const char *fd = getenv("PADDEBUG_FD");
  if (!fd || !*fd || strspn(fd, "0123456789") != strlen(fd)) return false;
  channel = atoi(fd);
  unsetenv("PADDEBUG_FD");
  if (channel < 3) { channel = -1; return false; }
  int one = 1;
  if (setsockopt(channel, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one)) ||
      fcntl(channel, F_SETFD, FD_CLOEXEC)) { disconnect(); return false; }
  intptr_t slide = _dyld_get_image_vmaddr_slide(0);
  if (!send_all(&slide, sizeof(slide))) { disconnect(); return false; }
  atexit(done);
  return true;
}

static bool prefix(const char *s) { return !strncmp(in, s, strlen(s)); }

static void inspect(const struct snapshot *s) {
  bool first = !started;
  if (first) {
    if (!begin()) return;
  } else {
    if (channel < 0) return;
    bool hit = false;
    for (size_t i = 0; i < sizeof(stops)/sizeof(stops[0]); ++i)
      if (stops[i] == s->pc) { hit = true; break; }
    if (!step && !hit) return;
    if (!packet(hit ? "T05thread:1;reason:breakpoint;" : "T05thread:1;reason:trace;")) {
      disconnect();
      return;
    }
  }
  step = false;
  unsigned char regs[268 + 512 + 8];
  memcpy(regs, s, 268);
  memcpy(regs + 268, s->simd, 512);
  memcpy(regs + 780, &s->fpsr, 4);
  memcpy(regs + 784, &s->fpcr, 4);
  while (receive()) {
    if (getenv("PADDEBUG_TRACE")) fprintf(stderr, "< %.160s\n", in);
    *out = 0;
    if (prefix("qSupported")) strcpy(out, "PacketSize=1000;QStartNoAckMode+");
    else if (prefix("QStartNoAckMode")) { no_ack = true; strcpy(out, "OK"); }
    else if (prefix("qHostInfo")) strcpy(out, "cputype:16777228;cpusubtype:0;ostype:macosx;vendor:apple;endian:little;ptrsize:8;");
    else if (prefix("qProcessInfo")) snprintf(out, sizeof(out),
        "pid:%x;cputype:100000c;cpusubtype:0;ostype:macosx;vendor:apple;endian:little;ptrsize:8;", getpid());
    else if (prefix("qShlibInfoAddr")) {
      struct task_dyld_info info = {0};
      mach_msg_type_number_t count = TASK_DYLD_INFO_COUNT;
      if (!task_info(mach_task_self(), TASK_DYLD_INFO, (task_info_t)&info, &count) &&
          info.all_image_info_addr)
        snprintf(out, sizeof(out), "%llx", (unsigned long long)info.all_image_info_addr);
    }
    else if (!strcmp(in, "qC")) strcpy(out, "QC1");
    else if (prefix("qfThreadInfo")) strcpy(out, "m1");
    else if (prefix("qsThreadInfo")) strcpy(out, "l");
    else if (prefix("qAttached")) strcpy(out, "1");
    else if (*in == '?' || prefix("qThreadStopInfo")) strcpy(out, "T05thread:1;");
    else if (*in == 'H' || *in == 'T') strcpy(out, "OK");
    else if (*in == 'g') hex(regs, sizeof(regs));
    else if (*in == 'p') {
      unsigned long i = strtoul(in+1, NULL, 16);
      if (i <= 32) hex(regs + i*8, 8);
      else if (i == 33) hex(regs + 264, 4);
      else if (i <= 65) hex(regs + 268 + (i-34)*16, 16);
      else if (i <= 67) hex(regs + 780 + (i-66)*4, 4);
      else strcpy(out, "E01");
    }
    else if (*in == 'm') read_memory();
    else if (prefix("Z0,") || prefix("z0,")) breakpoint();
    else if (*in == 'D') { packet("OK"); break; }
    else if (!strcmp(in, "k")) _exit(0);
    else if (*in == 's' || *in == 'c' || prefix("vCont;c") || prefix("vCont;s")) {
      step = *in == 's' || prefix("vCont;s");
      return;
    }
    if (!packet(out)) break;
  }
  disconnect();
}

void pd_visit(const struct snapshot *s) {
  int saved = errno;
  if (pthread_main_np()) inspect(s);
  errno = saved;
}
