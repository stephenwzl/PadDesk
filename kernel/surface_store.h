// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

namespace idroid {

// Logical offsets in surface-block requests span the memfd followed by an
// optional sparse file. Each complete allocation must fit in one file.
struct SurfaceStore {
  uint64_t ram, spill;

  bool contains(uint64_t at, uint64_t len) const {
    if (at < ram) return len && len <= ram - at;
    return len && at - ram < spill && len <= spill - (at - ram);
  }

  // 'taken' is sorted by logical offset, including allocations pending GPU release.
  template <class Ranges>
  bool place(const Ranges& taken, uint64_t len, uint64_t* at) const {
    uint64_t from = 0;
    for (const auto& [start, bytes] : taken) {
      if (from < ram && len > ram - from) from = ram;
      if (start >= from && start - from >= len) break;
      if (start + bytes > from) from = start + bytes;
    }
    if (from < ram && len > ram - from) from = ram;
    if (!contains(from, len)) return false;
    *at = from;
    return true;
  }
};

}  // namespace idroid
