//===- SelfContainment.h - Self-containment inference -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file declares the translation-unit-wide self-containment inference.
//
// An object is self-contained if it owns every object reachable from it.
// A self-contained object:
//  - never goes corrupt during its lifetime,
//    i.e. it never holds dangling pointers or references, and
//  - if it can be copied, then its copies are separate from it.
// A type is self-contained if all objects of that type are self-contained.
// Otherwise, it's a view.
// Swift imports self-contained types as `Escapable`.
//
// A class is self-contained if:
//  - each of its bases is self-contained, and
//  - each of its fields is either:
//    - a self-contained value, or
//    - an owned pointer to a self-contained pointee.
// An owned pointer is copied, moved and destroyed together with the class.
// Reference counted pointers are owned too.
//
// Results are reported through the -Wtype-ownership family of diagnostics.
//
// The inference depends on the lifetime safety analysis only through the
// LifetimeSafetyObserver extension point: a DestroyedFieldsCollector is
// registered with the per-function analysis, and consumed once afterwards.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_ANALYSIS_ANALYSES_OWNERSHIP_SELFCONTAINMENT_H
#define LLVM_CLANG_ANALYSIS_ANALYSES_OWNERSHIP_SELFCONTAINMENT_H

#include "clang/Analysis/Analyses/LifetimeSafety/Observer.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"

namespace clang {
class ASTContext;
class CXXRecordDecl;
class DiagnosticsEngine;
class FieldDecl;
} // namespace clang

namespace clang::ownership {

/// Accumulates, for each class whose destructor was analyzed, the set of
/// pointer fields the destructor was seen to destroy. Owned by the TU driver,
/// registered as the lifetime safety observer for every per-function pass, and
/// consumed by inferClassSelfContainment.
class DestroyedFieldsCollector final
    : public lifetimes::LifetimeSafetyObserver {
public:
  void onDestructorDestroysField(const CXXRecordDecl *Class,
                                 const FieldDecl *Field) override;

  /// The fields of \p Class its destructor was seen to destroy; empty if none.
  const llvm::DenseSet<const FieldDecl *> &
  getDestroyedFields(const CXXRecordDecl *Class) const;

private:
  llvm::DenseMap<const CXXRecordDecl *, llvm::DenseSet<const FieldDecl *>> Map;
};

/// Checks if any of the -Wtype-ownership diags are enabled.
bool shouldRunSelfContainmentInference(const DiagnosticsEngine &Diags);

/// Infers class-level self-containment across the whole translation unit.
///
/// \p Collector is the registry populated by the per-function lifetime safety
/// analyses; it must be complete by now. It is null if the lifetime safety
/// analysis did not run, in which case the destructors' effect on raw-pointer
/// fields is unknown.
void inferClassSelfContainment(
    ASTContext &Ctx, const DestroyedFieldsCollector *Collector = nullptr);

} // namespace clang::ownership

#endif // LLVM_CLANG_ANALYSIS_ANALYSES_OWNERSHIP_SELFCONTAINMENT_H
