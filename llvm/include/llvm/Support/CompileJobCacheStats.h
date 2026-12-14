//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file declares CompileJobCacheStats, the compile job cache statistics of
/// a build.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_SUPPORT_COMPILEJOBCACHESTATS_H
#define LLVM_SUPPORT_COMPILEJOBCACHESTATS_H

#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"

namespace llvm {

/// Compile job cache statistics, kept as counters in a file.
///
/// The file is an array of uint64_t slots indexed by Key. It is mapped into
/// memory and the slots are updated atomically, so concurrent processes add
/// to the same counters.
class CompileJobCacheStats {
public:
  /// The slots of the stats file.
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

  CompileJobCacheStats() : FD(-1) {}
  CompileJobCacheStats(CompileJobCacheStats &&Other)
      : FD(Other.FD), Map(std::move(Other.Map)) {
    Other.FD = -1;
  }
  ~CompileJobCacheStats() { close(); }

  /// Opens the existing stats file \p Path and initializes it if it is empty.
  /// Does not create the file, so a compiler that outlives cache-build-session
  /// does not leave a new one behind.
  LLVM_ABI Error open(StringRef Path);
  /// Unmaps and closes the stats file.
  LLVM_ABI void close();

  /// Returns the value of \p K, or 0 if the file is not open.
  LLVM_ABI uint64_t get(Key K) const;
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

} // namespace llvm

#endif // LLVM_SUPPORT_COMPILEJOBCACHESTATS_H
