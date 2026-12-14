//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file declares Stats, the compile job cache statistics stored in the
/// CAS directory.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CAS_STATS_H
#define LLVM_CAS_STATS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"

namespace llvm::cas {

/// Compile job cache statistics, kept as counters in the file "v1.stats" inside
/// an on-disk CAS directory.
///
/// The file is an array of uint64_t slots indexed by Key. It is mapped into
/// memory and the slots are updated atomically, so concurrent processes add
/// to the same counters. As in the rest of the on-disk CAS, the format version
/// is part of the file name.
class Stats {
public:
  /// The slots of the stats file. Changing them changes the file format, so
  /// bump the version in the file name, StatsFilename in Stats.cpp.
  enum class Key {
    Hit = 0,
    Miss = 1,
    MissResultNotFound = 2,
    BackendOutputNotFound = 3,
    Skipped = 4,
    DepscanTimeUs = 5,
    DepscanCount = 6,
    BackendKeyQueryTimeUs = 7,
    BackendKeyQueryCount = 8,
    BackendKeyUpdateTimeUs = 9,
    BackendKeyUpdateCount = 10,
    BackendLoadTimeUs = 11,
    BackendLoadCount = 12,
    BackendStoreTimeUs = 13,
    BackendStoreCount = 14,
    /// The number of slots, not a slot.
    NumKeys = 15,
  };

  Stats() : FD(-1) {}
  Stats(Stats &&Other) : FD(Other.FD), Map(std::move(Other.Map)) {
    Other.FD = -1;
  }
  ~Stats() { close(); }

  /// Returns whether the CAS directory \p Path has a stats file.
  LLVM_ABI static bool exists(StringRef Path);
  /// Opens the stats file in the CAS directory \p Path, creating the
  /// directory and the file if they do not exist.
  LLVM_ABI Error open(StringRef Path);
  /// Unmaps and closes the stats file.
  LLVM_ABI void close();

  /// Returns the value of \p K, or 0 if the file is not open.
  LLVM_ABI uint64_t get(Key K) const;
  /// Sets \p K to \p V. Does nothing if the file is not open.
  LLVM_ABI void set(Key K, uint64_t V);
  /// Adds \p V to \p K atomically. Does nothing if the file is not open.
  LLVM_ABI void inc(Key K, uint64_t V = 1);

private:
  bool isValidKey(Key K) const { return (Map && K < Key::NumKeys); }
  void *getKeySlotAddress(Key K) const {
    return reinterpret_cast<void *>(Map.data() +
                                    (uint64_t)K * sizeof(uint64_t));
  }
  int FD;
  sys::fs::mapped_file_region Map;
};

} // namespace llvm::cas

#endif // LLVM_CAS_STATS_H
