//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file implements Stats, the compile job cache statistics stored in the
/// CAS directory.
//
//===----------------------------------------------------------------------===//

#include "llvm/CAS/Stats.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include <atomic>

namespace llvm::cas {

static constexpr StringLiteral StatsFilename = "v1.stats";

bool Stats::exists(StringRef Path) {
  SmallString<256> FullPath(Path);
  sys::path::append(FullPath, StatsFilename);
  return sys::fs::exists(FullPath);
}

Error Stats::open(StringRef Path) {
  SmallString<256> FullPath(Path);
  sys::path::append(FullPath, StatsFilename);

  auto BypassSandbox = sys::sandbox::scopedDisable();

  if (auto EC = sys::fs::create_directories(Path))
    return createFileError(Path, EC);

  if (auto EC = sys::fs::openFileForReadWrite(
          FullPath, FD, sys::fs::CD_OpenAlways, sys::fs::OF_None))
    return createFileError(FullPath, EC);

  sys::fs::file_status Status;
  if (auto EC = sys::fs::status(FD, Status))
    return createFileError(FullPath, EC);
  bool IsNew = Status.getSize() == 0;

  auto Size = (uint64_t)(Key::NumKeys) * sizeof(uint64_t);

  if (auto EC = sys::fs::resize_file_before_mapping_readwrite(FD, Size))
    return createFileError(FullPath, EC);

  std::error_code EC;

  const char *Name = nullptr;
#ifdef _WIN32
  // Give the file mapping a name to ensure the same mappings are
  // shared across processes.
  SmallString<256> MapPath(FullPath);
  llvm::replace(MapPath, '\\', '/');
  std::string MapName = ("Local\\" + MapPath).str();
  Name = MapName.c_str();
#endif

  sys::fs::mapped_file_region M(sys::fs::convertFDToNativeFile(FD),
                                sys::fs::mapped_file_region::readwrite, Size, 0,
                                EC, Name);
  if (EC)
    return createFileError(FullPath, EC);

  Map = std::move(M);

  // Two processes that create the file at the same time can both see it as
  // new, and the second one can clear what the first one has counted. A lock
  // would slow down every compilation, and the statistics are meant for
  // troubleshooting and testing, so this is accepted.
  if (IsNew)
    for (unsigned K = 0; K < (unsigned)Key::NumKeys; ++K)
      new (getKeySlotAddress(Key(K))) std::atomic<uint64_t>(0);

  return Error::success();
}

void Stats::close() {
  if (Map)
    Map.unmap();
  if (FD != -1) {
    sys::Process::SafelyCloseFileDescriptor(FD);
    FD = -1;
  }
}

// The stats file, like the on-disk CAS, is bound to one machine, so it uses
// the host byte order.
//
// TODO: Use std::atomic_ref instead of casting the mapped slots to
// std::atomic<T> when we switch to C++20.

uint64_t Stats::get(Stats::Key K) const {
  if (!isValidKey(K))
    return 0;
  auto *AP = reinterpret_cast<std::atomic<uint64_t> *>(getKeySlotAddress(K));
  return AP->load(std::memory_order_relaxed);
}

void Stats::set(Stats::Key K, uint64_t V) {
  if (!isValidKey(K))
    return;
  auto *AP = reinterpret_cast<std::atomic<uint64_t> *>(getKeySlotAddress(K));
  AP->store(V, std::memory_order_relaxed);
}

void Stats::inc(Stats::Key K, uint64_t V) {
  if (!isValidKey(K))
    return;
  auto *AP = reinterpret_cast<std::atomic<uint64_t> *>(getKeySlotAddress(K));
  AP->fetch_add(V, std::memory_order_relaxed);
}

} // namespace llvm::cas
