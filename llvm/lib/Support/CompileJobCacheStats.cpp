//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file implements CompileJobCacheStats, the compile job cache statistics
/// of a build.
//
//===----------------------------------------------------------------------===//

#include "llvm/Support/CompileJobCacheStats.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Process.h"
#include <atomic>

using namespace llvm;

Error CompileJobCacheStats::open(StringRef Path) {
  auto BypassSandbox = sys::sandbox::scopedDisable();

  if (auto EC = sys::fs::openFileForReadWrite(
          Path, FD, sys::fs::CD_OpenExisting, sys::fs::OF_None))
    return createFileError(Path, EC);

  sys::fs::file_status Status;
  if (auto EC = sys::fs::status(FD, Status))
    return createFileError(Path, EC);
  bool IsNew = Status.getSize() == 0;

  auto Size = (uint64_t)(Key::NumKeys) * sizeof(uint64_t);

  if (!IsNew && Status.getSize() != Size)
    return createFileError(
        Path, createStringError("unexpected size of the statistics file"));

  if (IsNew)
    if (auto EC = sys::fs::resize_file_before_mapping_readwrite(FD, Size))
      return createFileError(Path, EC);

  std::error_code EC;

  const char *Name = nullptr;
#ifdef _WIN32
  // Give the file mapping a name to ensure the same mappings are
  // shared across processes.
  SmallString<256> MapPath(Path);
  llvm::replace(MapPath, '\\', '/');
  std::string MapName = ("Local\\" + MapPath).str();
  Name = MapName.c_str();
#endif

  sys::fs::mapped_file_region M(sys::fs::convertFDToNativeFile(FD),
                                sys::fs::mapped_file_region::readwrite, Size, 0,
                                EC, Name);
  if (EC)
    return createFileError(Path, EC);

  Map = std::move(M);

  if (IsNew)
    for (unsigned K = 0; K < (unsigned)Key::NumKeys; ++K)
      new (getKeySlotAddress(Key(K))) std::atomic<uint64_t>(0);

  return Error::success();
}

void CompileJobCacheStats::close() {
  if (Map)
    Map.unmap();
  if (FD != -1) {
    sys::Process::SafelyCloseFileDescriptor(FD);
    FD = -1;
  }
}

// The stats file is used on one machine, so it uses the host byte order.
//
// TODO: Use std::atomic_ref instead of casting the mapped slots to
// std::atomic<T> when we switch to C++20.

uint64_t CompileJobCacheStats::get(CompileJobCacheStats::Key K) const {
  if (!isValidKey(K))
    return 0;
  auto *AP = reinterpret_cast<std::atomic<uint64_t> *>(getKeySlotAddress(K));
  return AP->load(std::memory_order_relaxed);
}

void CompileJobCacheStats::inc(CompileJobCacheStats::Key K, uint64_t V) {
  if (!isValidKey(K))
    return;
  auto *AP = reinterpret_cast<std::atomic<uint64_t> *>(getKeySlotAddress(K));
  AP->fetch_add(V, std::memory_order_relaxed);
}
