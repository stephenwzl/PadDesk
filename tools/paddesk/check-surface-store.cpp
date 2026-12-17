// SPDX-License-Identifier: GPL-3.0-or-later
// c++ -std=c++17 -Wall -Wextra -Werror tools/paddesk/check-surface-store.cpp -o /tmp/check-surface-store
#include "../../kernel/surface_store.h"

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <limits>
#include <optional>
#include <random>
#include <utility>
#include <vector>

namespace {

using idroid::SurfaceStore;
using Ranges = std::vector<std::pair<uint64_t, uint64_t>>;
constexpr uint64_t kPage = 16384;
constexpr uint64_t kMax = std::numeric_limits<uint64_t>::max();

bool check_contains(const char* name, SurfaceStore store, uint64_t at, uint64_t len, bool expected) {
  if (store.contains(at, len) == expected) return true;
  std::fprintf(stderr, "FAIL %s: contains(%" PRIu64 ", %" PRIu64 ") expected %d\n",
               name, at, len, expected);
  return false;
}

bool check_place(const char* name, SurfaceStore store, const Ranges& taken, uint64_t len,
                 std::optional<uint64_t> expected) {
  uint64_t at = 0;
  const bool placed = store.place(taken, len, &at);
  if (placed == expected.has_value() && (!placed || at == *expected)) return true;
  std::fprintf(stderr, "FAIL %s: ram=%" PRIu64 ", spill=%" PRIu64 ", len=%" PRIu64 ": ",
               name, store.ram, store.spill, len);
  if (expected) std::fprintf(stderr, "expected offset %" PRIu64 ", ", *expected);
  else std::fprintf(stderr, "expected no placement, ");
  if (placed) std::fprintf(stderr, "got offset %" PRIu64 "\n", at);
  else std::fprintf(stderr, "got no placement\n");
  return false;
}

bool deterministic() {
  const SurfaceStore two_files{8 * kPage, 4 * kPage};
  const SurfaceStore near_limit{kMax - 8, 8};
  return check_contains("whole RAM", two_files, 0, 8 * kPage, true) &&
         check_contains("whole spill", two_files, 8 * kPage, 4 * kPage, true) &&
         check_contains("cross-file range", two_files, 7 * kPage, 2 * kPage, false) &&
         check_contains("after spill", two_files, 12 * kPage, 1, false) &&
         check_contains("zero length", two_files, 0, 0, false) &&
         check_contains("end at uint64_t limit", near_limit, kMax - 8, 8, true) &&
         check_contains("length overflows end", near_limit, kMax - 8, 9, false) &&
         check_contains("offset equals end", near_limit, kMax, 1, false) &&
         check_contains("huge length at nonzero offset", near_limit, 1, kMax, false) &&
         check_place("first hole", two_files, {{0, kPage}, {3 * kPage, kPage}},
                     2 * kPage, kPage) &&
         check_place("fragmented RAM spills", two_files,
                     {{0, kPage}, {3 * kPage, 2 * kPage}, {7 * kPage, kPage}},
                     3 * kPage, 8 * kPage) &&
         check_place("hole at join stays in one file", two_files,
                     {{0, 7 * kPage}, {9 * kPage, kPage}}, 2 * kPage, 10 * kPage) &&
         check_place("request larger than either file", two_files, {}, 9 * kPage, std::nullopt) &&
         check_place("full", two_files, {{0, 8 * kPage}, {8 * kPage, 4 * kPage}},
                     kPage, std::nullopt) &&
         check_place("no spill", {kPage, 0}, {{0, kPage}}, 1, std::nullopt) &&
         check_place("zero-length allocation", two_files, {}, 0, std::nullopt) &&
         check_place("last byte before limit", near_limit,
                     {{0, kMax - 8}, {kMax - 8, 7}}, 1, kMax - 1) &&
         check_place("full at uint64_t limit", near_limit,
                     {{0, kMax - 8}, {kMax - 8, 8}}, 1, std::nullopt);
}

using Pages = std::vector<uint8_t>;

std::optional<uint64_t> first_free(const Pages& pages, size_t base, size_t count) {
  if (count == 0 || count > pages.size()) return std::nullopt;
  for (size_t start = 0; start <= pages.size() - count; ++start) {
    const auto from = pages.begin() + start;
    if (std::none_of(from, from + count, [](uint8_t used) { return used != 0; })) {
      return (base + start) * kPage;
    }
  }
  return std::nullopt;
}

void reserve_random(Pages& pages, size_t base, Ranges& taken, std::mt19937& random) {
  for (size_t page = 0; page < pages.size(); ++page) {
    if (random() % 2 != 0) {
      pages[page] = 1;
      taken.emplace_back((base + page) * kPage, kPage);
    }
  }
}

bool random_layouts() {
  std::mt19937 random(0x109);
  for (unsigned trial = 0; trial < 4096; ++trial) {
    Pages ram(random() % 17);
    Pages spill(random() % 17);
    const SurfaceStore store{ram.size() * kPage, spill.size() * kPage};
    Ranges taken;
    reserve_random(ram, 0, taken, random);
    reserve_random(spill, ram.size(), taken, random);
    for (size_t count = 0; count <= ram.size() + spill.size() + 1; ++count) {
      auto expected = first_free(ram, 0, count);
      if (!expected) expected = first_free(spill, ram.size(), count);
      if (!check_place("random layout", store, taken, count * kPage, expected)) {
        std::fprintf(stderr, "Reproduce with seed 0x109, trial %u\n", trial);
        return false;
      }
    }
  }
  return true;
}

}  // namespace

int main() {
  if (!deterministic() || !random_layouts()) return 1;
  std::puts("PASS surface store boundary cases and 4096 randomized layouts");
}
