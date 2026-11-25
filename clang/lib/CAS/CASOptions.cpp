//===- CASOptions.cpp -----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/CAS/CASOptions.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticCAS.h"
#include "llvm/CAS/ActionCache.h"
#include "llvm/CAS/BuiltinUnifiedCASDatabases.h"
#include "llvm/CAS/ObjectStore.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Path.h"

using namespace clang;
using namespace llvm::cas;

namespace {
/// Databases one job of this process keeps open for the next one.
struct OpenedDatabases {
  CASConfiguration Config;
  std::shared_ptr<llvm::cas::ObjectStore> CAS;
  std::shared_ptr<llvm::cas::ActionCache> ActionCache;
};
} // namespace

static OpenedDatabases &getOpenedDatabases() {
  static OpenedDatabases DBs;
  return DBs;
}

void CASOptions::keepDatabasesOpen(
    std::shared_ptr<llvm::cas::ObjectStore> CAS,
    std::shared_ptr<llvm::cas::ActionCache> ActionCache) const {
  OpenedDatabases &DBs = getOpenedDatabases();
  DBs.Config = *this;
  DBs.CAS = std::move(CAS);
  DBs.ActionCache = std::move(ActionCache);
}

std::pair<std::shared_ptr<llvm::cas::ObjectStore>,
          std::shared_ptr<llvm::cas::ActionCache>>
CASOptions::takeOpenedDatabases() const {
  OpenedDatabases &DBs = getOpenedDatabases();
  if (!DBs.CAS || !DBs.ActionCache ||
      static_cast<const CASConfiguration &>(*this) != DBs.Config)
    return {nullptr, nullptr};
  return {std::move(DBs.CAS), std::move(DBs.ActionCache)};
}

std::pair<std::shared_ptr<llvm::cas::ObjectStore>,
          std::shared_ptr<llvm::cas::ActionCache>>
CASOptions::createDatabases(DiagnosticsEngine &Diags,
                            bool CreateEmptyDBsOnFailure) const {
  auto DBs = CASConfiguration::createDatabases();
  if (DBs)
    return std::move(*DBs);

  Diags.Report(diag::err_cas_cannot_be_initialized)
      << toString(DBs.takeError());

  if (CreateEmptyDBsOnFailure)
    return {llvm::cas::createInMemoryCAS(),
            llvm::cas::createInMemoryActionCache()};
  return {nullptr, nullptr};
}

void CASOptions::ensurePersistentCAS() {
  switch (getKind()) {
  case InMemoryCAS:
    CASPath = "auto";
    break;
  case OnDiskCAS:
    break;
  }
}
