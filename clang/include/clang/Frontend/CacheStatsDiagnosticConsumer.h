//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file declares CacheStatsDiagnosticConsumer, which collects the
/// compile job cache remarks into a cache statistics.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_FRONTEND_CACHESTATSDIAGNOSTICCONSUMER_H
#define LLVM_CLANG_FRONTEND_CACHESTATSDIAGNOSTICCONSUMER_H

#include "clang/Basic/Diagnostic.h"
#include "llvm/Support/CompileJobCacheStats.h"
#include <memory>

namespace clang {

/// Collects the compile job cache remarks (remark_compile_job_cache_*) into
/// llvm::CompileJobCacheStats. Passes the other diagnostics and the cache
/// remarks enabled on the command line to the wrapped consumer.
class CacheStatsDiagnosticConsumer : public DiagnosticConsumer {
public:
  /// Sets up the statistics storage in \p StatsFile and injects a
  /// CacheStatsDiagnosticConsumer into \p Diags.
  static void insertDiagConsumer(DiagnosticsEngine &Diags, StringRef StatsFile);

  CacheStatsDiagnosticConsumer(DiagnosticsEngine &Diags,
                               DiagnosticConsumer *Next,
                               std::unique_ptr<DiagnosticConsumer> NextOwner,
                               llvm::CompileJobCacheStats &&Stats);

  void clear() override {
    DiagnosticConsumer::clear();
    NextClient->clear();
  }

  void BeginSourceFile(const LangOptions &LO, const Preprocessor *PP) override {
    NextClient->BeginSourceFile(LO, PP);
  }

  void EndSourceFile() override { NextClient->EndSourceFile(); }

  bool IncludeInDiagnosticCounts() const override {
    return NextClient->IncludeInDiagnosticCounts();
  }

  void HandleDiagnostic(DiagnosticsEngine::Level DiagLevel,
                        const Diagnostic &Info) override;

private:
  DiagnosticConsumer *NextClient;
  std::unique_ptr<DiagnosticConsumer> NextClientOwner;
  llvm::CompileJobCacheStats Stats;

  bool HitEnabled = false;
  bool MissEnabled = false;
  bool MissResultNotFoundEnabled = false;
  bool BackendOutputNotFoundEnabled = false;
  bool SkippedEnabled = false;
  bool TimingBackendKeyQueryEnabled = false;
  bool TimingBackendKeyUpdateEnabled = false;
  bool TimingBackendLoadEnabled = false;
  bool TimingBackendStoreEnabled = false;
  bool TimingDepscanEnabled = false;
};

} // end namespace clang

#endif // LLVM_CLANG_FRONTEND_CACHESTATSDIAGNOSTICCONSUMER_H
