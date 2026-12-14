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
/// compile job cache remarks into the CAS stats.
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/CacheStatsDiagnosticConsumer.h"
#include "clang/Basic/DiagnosticCAS.h"
#include "clang/CAS/CASOptions.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/Process.h"
#include <cmath>
#include <optional>

using namespace clang;

bool CacheStatsDiagnosticConsumer::setupIfEnabled(DiagnosticsEngine &Diags,
                                                  const CASOptions &CASOpts) {
  // Statistics are enabled by an environment variable, not a compiler option,
  // so that they do not change the cache key or the compilation.
  if (!llvm::sys::Process::GetEnv("LLVM_CACHE_CAS_STATS"))
    return true;
  // Statistics are kept only for the builtin on-disk CAS.
  if (CASOpts.getKind() != CASOptions::OnDiskCAS || !CASOpts.PluginPath.empty())
    return true;
  llvm::SmallString<256> CASPath;
  llvm::cas::Stats Stats;
  if (auto Err = CASOpts.getResolvedCASPath(CASPath)) {
    Diags.Report(diag::err_cas_stats_cannot_be_initialized)
        << llvm::toString(std::move(Err));
    return false;
  }
  if (auto Err = Stats.open(CASPath)) {
    Diags.Report(diag::err_cas_stats_cannot_be_initialized)
        << llvm::toString(std::move(Err));
    return false;
  }

  // Take the current consumer with its ownership and put this consumer in
  // front of it.
  DiagnosticConsumer *NextClient = Diags.getClient();
  std::unique_ptr<DiagnosticConsumer> NextClientOwner = Diags.takeClient();
  Diags.setClient(new CacheStatsDiagnosticConsumer(
      Diags, NextClient, std::move(NextClientOwner), std::move(Stats)));
  return true;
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
    std::unique_ptr<DiagnosticConsumer> NextOwner, llvm::cas::Stats &&Stats)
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

/// Returns the time of a timing remark in microseconds. A timing remark has
/// one argument, the time in seconds as text, such as "0.001234s". Returns
/// std::nullopt if the argument is malformed.
static std::optional<uint64_t>
getRemarkTimingInMicroseconds(const Diagnostic &Info) {
  StringRef SecondsText = Info.getArgStdStr(0);
  if (!SecondsText.consume_back("s"))
    return std::nullopt;
  double Seconds;
  if (!llvm::to_float(SecondsText, Seconds))
    return std::nullopt;
  // Rejects negative and implausibly large values.
  constexpr double MaxSeconds = 1e9;
  if (Seconds < 0 || Seconds >= MaxSeconds)
    return std::nullopt;
  constexpr double MicrosecondsPerSecond = 1e6;
  return static_cast<uint64_t>(std::llround(Seconds * MicrosecondsPerSecond));
}

void CacheStatsDiagnosticConsumer::HandleDiagnostic(
    DiagnosticsEngine::Level Level, const Diagnostic &Info) {
  // Default implementation (Warnings/errors count).
  DiagnosticConsumer::HandleDiagnostic(Level, Info);

  if (Level == DiagnosticsEngine::Remark) {
    auto AddTime = [&](llvm::cas::Stats::Key TimeKey,
                       llvm::cas::Stats::Key CountKey) {
      if (auto Microseconds = getRemarkTimingInMicroseconds(Info)) {
        Stats.inc(TimeKey, *Microseconds);
        Stats.inc(CountKey);
      }
    };

    switch (Info.getID()) {
    case diag::remark_compile_job_cache_hit:
      Stats.inc(llvm::cas::Stats::Key::Hit);
      if (!HitEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_miss:
      Stats.inc(llvm::cas::Stats::Key::Miss);
      if (!MissEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_miss_result_not_found:
      Stats.inc(llvm::cas::Stats::Key::MissResultNotFound);
      if (!MissResultNotFoundEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_backend_output_not_found:
      Stats.inc(llvm::cas::Stats::Key::BackendOutputNotFound);
      if (!BackendOutputNotFoundEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_skipped:
      Stats.inc(llvm::cas::Stats::Key::Skipped);
      if (!SkippedEnabled)
        return;
      break;

    case diag::remark_compile_job_cache_timing_depscan:
      AddTime(llvm::cas::Stats::Key::DepscanTimeUs,
              llvm::cas::Stats::Key::DepscanCount);
      if (!TimingDepscanEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_key_query:
      AddTime(llvm::cas::Stats::Key::BackendKeyQueryTimeUs,
              llvm::cas::Stats::Key::BackendKeyQueryCount);
      if (!TimingBackendKeyQueryEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_key_update:
      AddTime(llvm::cas::Stats::Key::BackendKeyUpdateTimeUs,
              llvm::cas::Stats::Key::BackendKeyUpdateCount);
      if (!TimingBackendKeyUpdateEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_load:
      AddTime(llvm::cas::Stats::Key::BackendLoadTimeUs,
              llvm::cas::Stats::Key::BackendLoadCount);
      if (!TimingBackendLoadEnabled)
        return;
      break;
    case diag::remark_compile_job_cache_timing_backend_store:
      AddTime(llvm::cas::Stats::Key::BackendStoreTimeUs,
              llvm::cas::Stats::Key::BackendStoreCount);
      if (!TimingBackendStoreEnabled)
        return;
      break;

    default:
      break;
    }
  }

  NextClient->HandleDiagnostic(Level, Info);
}
