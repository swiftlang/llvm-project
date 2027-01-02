//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
/// \file
/// This file implements CacheStatsDiagnosticConsumer, which collects the
/// compile job cache remarks into a statistics file.
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/CacheStatsDiagnosticConsumer.h"
#include "clang/Basic/DiagnosticCAS.h"
#include "llvm/ADT/StringExtras.h"
#include <cmath>
#include <optional>

using namespace clang;

void CacheStatsDiagnosticConsumer::insertDiagConsumer(DiagnosticsEngine &Diags,
                                                      StringRef StatsFile) {
  llvm::CompileJobCacheStats Stats;
  if (auto Err = Stats.open(StatsFile)) {
    // A failure opening the statistics file should not fail the build.
    Diags.Report(diag::warn_compile_job_cache_stats_file)
        << llvm::toString(std::move(Err));
    return;
  }

  // Take the current consumer with its ownership and put this consumer in
  // front of it.
  DiagnosticConsumer *NextClient = Diags.getClient();
  std::unique_ptr<DiagnosticConsumer> NextClientOwner = Diags.takeClient();
  Diags.setClient(new CacheStatsDiagnosticConsumer(
      Diags, NextClient, std::move(NextClientOwner), std::move(Stats)));
}

/// Returns whether the remark was enabled on the command line.
static bool forceRemark(DiagnosticsEngine &Diags, unsigned DiagID) {
  if (Diags.getDiagnosticLevel(DiagID, SourceLocation()) >=
      DiagnosticsEngine::Remark)
    return true;
  Diags.setSeverity(DiagID, diag::Severity::Remark, SourceLocation());
  return false;
}

CacheStatsDiagnosticConsumer::CacheStatsDiagnosticConsumer(
    DiagnosticsEngine &Diags, DiagnosticConsumer *Next,
    std::unique_ptr<DiagnosticConsumer> NextOwner,
    llvm::CompileJobCacheStats &&Stats)
    : NextClient(Next), NextClientOwner(std::move(NextOwner)),
      Stats(std::move(Stats)) {
  HitEnabled = forceRemark(Diags, diag::remark_compile_job_cache_hit);
  MissEnabled = forceRemark(Diags, diag::remark_compile_job_cache_miss);
  MissResultNotFoundEnabled =
      forceRemark(Diags, diag::remark_compile_job_cache_miss_result_not_found);
  BackendOutputNotFoundEnabled = forceRemark(
      Diags, diag::remark_compile_job_cache_backend_output_not_found);
  SkippedEnabled = forceRemark(Diags, diag::remark_compile_job_cache_skipped);
  TimingBackendKeyQueryEnabled = forceRemark(
      Diags, diag::remark_compile_job_cache_timing_backend_key_query);
  TimingBackendKeyUpdateEnabled = forceRemark(
      Diags, diag::remark_compile_job_cache_timing_backend_key_update);
  TimingBackendLoadEnabled =
      forceRemark(Diags, diag::remark_compile_job_cache_timing_backend_load);
  TimingBackendStoreEnabled =
      forceRemark(Diags, diag::remark_compile_job_cache_timing_backend_store);
  TimingDepscanEnabled =
      forceRemark(Diags, diag::remark_compile_job_cache_timing_depscan);
}

void CacheStatsDiagnosticConsumer::HandleDiagnostic(
    DiagnosticsEngine::Level Level, const Diagnostic &Info) {
  // Default implementation (Warnings/errors count).
  DiagnosticConsumer::HandleDiagnostic(Level, Info);

  if (Level == DiagnosticsEngine::Remark) {
    auto AddTime = [&](llvm::CompileJobCacheStats::Key TimeKey,
                       llvm::CompileJobCacheStats::Key CountKey) {
      /// A timing remark has one argument, the time in seconds as text (for
      /// example "0.001234s").
      StringRef SecondsText = Info.getArgStdStr(0);
      if (!SecondsText.consume_back("s"))
        return;
      double Seconds;
      if (!llvm::to_float(SecondsText, Seconds))
        return;
      // Rejects negative and implausibly large values.
      constexpr double MaxSeconds = 1e9;
      if (Seconds < 0 || Seconds >= MaxSeconds)
        return;
      constexpr double MicrosecondsPerSecond = 1e6;
      auto Microseconds =
          static_cast<uint64_t>(std::llround(Seconds * MicrosecondsPerSecond));
      Stats.inc(TimeKey, Microseconds);
      Stats.inc(CountKey);
    };

    switch (Info.getID()) {
    case diag::remark_compile_job_cache_hit:
      Stats.inc(llvm::CompileJobCacheStats::Key::Hit);
      if (!HitEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_miss:
      Stats.inc(llvm::CompileJobCacheStats::Key::Miss);
      if (!MissEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_miss_result_not_found:
      Stats.inc(llvm::CompileJobCacheStats::Key::MissResultNotFound);
      if (!MissResultNotFoundEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_backend_output_not_found:
      Stats.inc(llvm::CompileJobCacheStats::Key::BackendOutputNotFound);
      if (!BackendOutputNotFoundEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_skipped:
      Stats.inc(llvm::CompileJobCacheStats::Key::Skipped);
      if (!SkippedEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_depscan:
      AddTime(llvm::CompileJobCacheStats::Key::DepscanTimeUs,
              llvm::CompileJobCacheStats::Key::DepscanCount);
      if (!TimingDepscanEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_key_query:
      AddTime(llvm::CompileJobCacheStats::Key::BackendKeyQueryTimeUs,
              llvm::CompileJobCacheStats::Key::BackendKeyQueryCount);
      if (!TimingBackendKeyQueryEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_key_update:
      AddTime(llvm::CompileJobCacheStats::Key::BackendKeyUpdateTimeUs,
              llvm::CompileJobCacheStats::Key::BackendKeyUpdateCount);
      if (!TimingBackendKeyUpdateEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_load:
      AddTime(llvm::CompileJobCacheStats::Key::BackendLoadTimeUs,
              llvm::CompileJobCacheStats::Key::BackendLoadCount);
      if (!TimingBackendLoadEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_store:
      AddTime(llvm::CompileJobCacheStats::Key::BackendStoreTimeUs,
              llvm::CompileJobCacheStats::Key::BackendStoreCount);
      if (!TimingBackendStoreEnabled)
        return;
      break;
    default:
      break;
    }
  }

  NextClient->HandleDiagnostic(Level, Info);
}
