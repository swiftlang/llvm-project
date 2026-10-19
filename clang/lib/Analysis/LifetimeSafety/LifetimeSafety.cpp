//===- LifetimeSafety.cpp - C++ Lifetime Safety Analysis -*--------- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the main LifetimeSafetyAnalysis class, which coordinates
// the various components (fact generation, loan propagation, live origins
// analysis, and checking) to detect lifetime safety violations in C++ code.
//
//===----------------------------------------------------------------------===//
#include "clang/Analysis/Analyses/LifetimeSafety/LifetimeSafety.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Type.h"
#include "clang/AST/TypeBase.h"
#include "clang/Analysis/Analyses/LifetimeSafety/Checker.h"
#include "clang/Analysis/Analyses/LifetimeSafety/Facts.h"
#include "clang/Analysis/Analyses/LifetimeSafety/FactsGenerator.h"
#include "clang/Analysis/Analyses/LifetimeSafety/LifetimeStats.h"
#include "clang/Analysis/Analyses/LifetimeSafety/LiveOrigins.h"
#include "clang/Analysis/Analyses/LifetimeSafety/LoanPropagation.h"
#include "clang/Analysis/Analyses/LifetimeSafety/Origins.h"
#include "clang/Analysis/AnalysisDeclContext.h"
#include "clang/Analysis/CFG.h"
#include "clang/Basic/LLVM.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Debug.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/TimeProfiler.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>
#include <variant>

namespace clang::lifetimes {
namespace internal {

#ifndef NDEBUG
static void DebugOnlyFunction(AnalysisDeclContext &AC, const CFG &Cfg,
                              FactManager &FactMgr,
                              const LoanPropagationAnalysis *LPA) {
  std::string Name;
  if (const Decl *D = AC.getDecl()) {
    if (const auto *ND = dyn_cast<NamedDecl>(D))
      Name = ND->getQualifiedNameAsString();
  };
  DEBUG_WITH_TYPE(Name.c_str(), AC.getDecl()->dumpColor());
  DEBUG_WITH_TYPE(Name.c_str(), Cfg.dump(AC.getASTContext().getLangOpts(),
                                         /*ShowColors=*/true));
  DEBUG_WITH_TYPE(Name.c_str(), FactMgr.dump(Cfg, AC, LPA));
}
#endif

LifetimeSafetyAnalysis::LifetimeSafetyAnalysis(
    AnalysisDeclContext &AC, LifetimeSafetySemaHelper *SemaHelper,
    const LifetimeSafetyOpts &LSOpts)
    : AC(AC), SemaHelper(SemaHelper), LSOpts(LSOpts) {}

namespace {
enum class Result {
  TriviallySelfContained,
  SelfContained,
  Unknown,
  NotSelfContained,
};
[[nodiscard]]
Result latticeJoinResult(Result L, Result R) {
  return std::max(L, R);
}

llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, Result R) {
  switch (R) {
  case Result::TriviallySelfContained:
    return OS << "TriviallySelfContained";
  case Result::SelfContained:
    return OS << "SelfContained";
  case Result::Unknown:
    return OS << "Unknown";
  case Result::NotSelfContained:
    return OS << "NotSelfContained";
  }
  llvm_unreachable("unknown Result");
}

auto hasSwiftAttrAttr(StringRef Str) {
  return [=](const SwiftAttrAttr *A) { return A->getAttribute() == Str; };
}

bool hasSelfContainedAttr(const RecordDecl *D) {
  return llvm::any_of(D->specific_attrs<SwiftAttrAttr>(),
                      hasSwiftAttrAttr("Escapable"));
}
bool hasViewAttr(const RecordDecl *D) {
  return llvm::any_of(D->specific_attrs<SwiftAttrAttr>(),
                      hasSwiftAttrAttr("~Escapable"));
}

struct ReferenceField {
  const FieldDecl *Field;
};
struct UnmanagedRawPtrField {
  const FieldDecl *Field;
};
struct BadBase {
  CXXBaseSpecifier Base;

  LLVM_ATTRIBUTE_RETURNS_NONNULL const CXXRecordDecl *asDecl() const {
    return Base.getType()->getAsCXXRecordDecl();
  }

  bool trustedViewAttribute() const { return hasViewAttr(asDecl()); }
};
struct BadField {
  const FieldDecl *Field;

  /*Nullable*/ const RecordDecl *asRecord() const {
    return Field->getType()->getAsCXXRecordDecl();
  }

  bool trustedViewAttribute() const {
    if (const auto *Record = asRecord())
      return hasViewAttr(Record);
    return false;
  }
};

class Reason {
public:
  /*implicit*/ Reason(ReferenceField R) : Data{std::move(R)} {}
  /*implicit*/ Reason(UnmanagedRawPtrField R) : Data{std::move(R)} {}
  /*implicit*/ Reason(BadBase R) : Data{std::move(R)} {}
  /*implicit*/ Reason(BadField R) : Data{std::move(R)} {}

  void dump(llvm::raw_ostream &OS) const;

private:
  std::variant<ReferenceField, UnmanagedRawPtrField, BadBase, BadField> Data;
};

template <class... Ts> struct Overloaded : Ts... {
  using Ts::operator()...;
};
template <class... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;

void Reason::dump(llvm::raw_ostream &OS) const {
  auto ViaName = [](bool TrustedViewAttribute) {
    return TrustedViewAttribute ? "view" : "inferred";
  };
  Overloaded Explainer{
      [&](ReferenceField Reason) {
        OS << "  - reference field '" << Reason.Field->getNameAsString()
           << "'\n";
      },
      [&](UnmanagedRawPtrField Reason) {
        OS << "  - unmanaged raw-pointer field '"
           << Reason.Field->getNameAsString() << "'\n";
      },
      [&](const BadBase &Reason) {
        OS << "  - base '"
           << Reason.Base.getType()->getAsCXXRecordDecl()->getNameAsString()
           << "' is not self-contained ("
           << ViaName(Reason.trustedViewAttribute()) << ")\n";
      },
      [&](const BadField &Reason) {
        OS << "  - field '" << Reason.Field->getNameAsString()
           << "' is not self-contained ("
           << ViaName(Reason.trustedViewAttribute()) << ")\n";
      },
  };
  std::visit(Explainer, Data);
}

struct Explanation {
  Result Outcome;
  // Non-empty only when Outcome == NotSelfContained.
  llvm::SmallVector<Reason> Reasons;
};

static const Type *unwrapTypeOnce(const Type *T) {
  if (const auto *AT = T->getAsCanonical<ArrayType>())
    return AT->getElementType().getTypePtr();
  if (const auto *CT = T->getAsCanonical<ComplexType>())
    return CT->getElementType().getTypePtr();
  if (const auto *VT = T->getAsCanonical<VectorType>())
    return VT->getElementType().getTypePtr();
  if (const auto *AT = T->getAsCanonical<AtomicType>())
    return AT->getValueType().getTypePtr();
  return T;
}
const Type *unwrapType(QualType Ty) {
  CanQualType CanonicalTy = Ty->getCanonicalTypeUnqualified();
  const Type *T = CanonicalTy->getTypePtr();
  while (true) {
    const Type *Curr = unwrapTypeOnce(T);
    if (Curr == T)
      return T;
    T = Curr;
  }
}

class MyChecker final : public DynamicRecursiveASTVisitor {
public:
  MyChecker() {
    ShouldVisitTemplateInstantiations = true;
    ShouldWalkTypesOfTypeLocs = false;
    ShouldVisitImplicitCode = false;
    ShouldVisitLambdaBody = true;
  }

  bool VisitRecordDecl(RecordDecl *R) final {
    if (R->isDependentContext())
      return true;

    if (!R->isThisDeclarationADefinition())
      return true;

    Explanation InferenceResult = inferDefinitionOfClass(R);

    if (auto TrustedResult = hasSomeAttribute(R)) {
      if (TrustedResult.value() != InferenceResult.Outcome) {
        llvm::errs()
            << "!! inference mismatches with the promised attribute:\n";
        llvm::errs() << "  promised: " << TrustedResult.value() << "\n";
        llvm::errs() << "  inferred: " << InferenceResult.Outcome << "\n";
      }
    }

    llvm::errs() << R->getNameAsString() << ": " << InferenceResult.Outcome
                 << "\n";
    for (const Reason &Rs : InferenceResult.Reasons) {
      Rs.dump(llvm::errs());
    }
    return true;
  }

private:
  static std::optional<Result> hasSomeAttribute(const RecordDecl *R) {
    if (hasSelfContainedAttr(R))
      return Result::SelfContained;
    if (hasViewAttr(R))
      return Result::NotSelfContained;
    return std::nullopt;
  }

  Result useOfClass(const RecordDecl *R) {
    if (auto TrustedResult = hasSomeAttribute(R))
      return TrustedResult.value();
    return inferDefinitionOfClass(R).Outcome;
  }

  Explanation inferDefinitionOfClass(const RecordDecl *R) {
    if (auto It = Cache.find(R); It != Cache.end())
      return It->second;

    Result Res = Result::TriviallySelfContained;
    llvm::SmallVector<Reason> Reasons;

    // Fold the bases.
    if (const auto *Class = dyn_cast<CXXRecordDecl>(R);
        Class && Class->isCompleteDefinition()) {
      for (const CXXBaseSpecifier &BaseSpec : Class->bases()) {
        CXXRecordDecl *Base = BaseSpec.getType()->getAsCXXRecordDecl();
        Result BaseRes = useOfClass(Base);
        Res = latticeJoinResult(Res, BaseRes);
        if (BaseRes == Result::NotSelfContained)
          Reasons.push_back(BadBase{BaseSpec});
      }
    }

    // Fold the fields.
    llvm::SmallVector<const FieldDecl *> RawPointerFields;
    for (const auto *F : R->fields()) {
      const Type *Ty = unwrapType(F->getType());

      if (Ty->isReferenceType()) {
        Res = Result::NotSelfContained;
        Reasons.push_back(ReferenceField{F});
      }

      if (Ty->isPointerType()) {
        if (!Ty->isFunctionPointerType() && !Ty->isMemberPointerType())
          RawPointerFields.push_back(F);
      }

      if (const auto *FieldRec = Ty->getAsRecordDecl()) {
        Result FieldRes = useOfClass(FieldRec);
        Res = latticeJoinResult(Res, FieldRes);
        if (FieldRes == Result::NotSelfContained)
          Reasons.push_back(BadField{F});
      }
    }

    // Query LifetimeSafetyAnalysis if the given Field was destroyed in the
    // destructor of the class.
    llvm::SmallVector<const FieldDecl *> UnmanagedRawPointers;
    if (const auto *Class = dyn_cast<CXXRecordDecl>(R)) {
      const auto &Destroyed = getDestroyedFieldsRegistry().lookup(Class);
      auto IsNotDestroyedInDtor = [&](const FieldDecl *F) {
        return !Destroyed.contains(F);
      };
      append_range(UnmanagedRawPointers,
                   make_filter_range(RawPointerFields, IsNotDestroyedInDtor));
    }

    // Let's check what raw-pointers are left.
    if (!UnmanagedRawPointers.empty()) {
      Res = Result::NotSelfContained;
      for (const FieldDecl *F : UnmanagedRawPointers)
        Reasons.push_back(UnmanagedRawPtrField{F});
    }

    auto [Place, Inserted] =
        Cache.try_emplace(R, Explanation{Res, std::move(Reasons)});
    assert(Inserted);
    return Place->second;
  }

  /// Memoizes self-containment results (and their provenance) for records
  /// visited during this whole-TU traversal. Owned by the checker (reset per
  /// traversal); the destroyed-fields registry it consults is fully populated
  /// before the traversal runs.
  llvm::DenseMap<const RecordDecl *, Explanation> Cache;
};
} // namespace

void LifetimeSafetyAnalysis::run() {
  llvm::TimeTraceScope TimeProfile("LifetimeSafetyAnalysis");

  const CFG &Cfg = *AC.getCFG();
  if (LSOpts.MaxCFGBlocks > 0 && Cfg.getNumBlockIDs() > LSOpts.MaxCFGBlocks) {
    DEBUG_WITH_TYPE(
        "LifetimeSafety", std::string FuncName = "<unknown>";
        if (const Decl *D = AC.getDecl()) if (const auto *ND =
                                                  dyn_cast<NamedDecl>(D))
            FuncName = ND->getQualifiedNameAsString();
        llvm::dbgs() << "LifetimeSafety: Skipping function " << FuncName
                     << "due to large CFG: " << Cfg.getNumBlockIDs()
                     << " blocks (threshold: " << LSOpts.MaxCFGBlocks << ")\n");
    return;
  }

  FactMgr = std::make_unique<FactManager>(AC, Cfg);

  FactsGenerator FactGen(*FactMgr, AC, LSOpts);
  FactGen.run();

  /// TODO(opt): Consider optimizing individual blocks before running the
  /// dataflow analysis.
  /// 1. Expression Origins: These are assigned once and read at most once,
  ///    forming simple chains. These chains can be compressed into a single
  ///    assignment.
  /// 2. Block-Local Loans: Origins of expressions are never read by other
  ///    blocks; only Decls are visible.  Therefore, loans in a block that
  ///    never reach an Origin associated with a Decl can be safely dropped by
  ///    the analysis.
  /// 3. Collapse ExpireFacts belonging to same source location into a single
  ///    Fact.
  LoanPropagation = std::make_unique<LoanPropagationAnalysis>(
      Cfg, AC, *FactMgr, Factory.OriginMapFactory, Factory.LoanSetFactory);

  LiveOrigins = std::make_unique<LiveOriginsAnalysis>(
      Cfg, AC, *FactMgr, Factory.LivenessMapFactory);

  MovedLoans = std::make_unique<MovedLoansAnalysis>(
      Cfg, AC, *FactMgr, *LoanPropagation, *LiveOrigins, FactMgr->getLoanMgr(),
      Factory.MovedLoansMapFactory);

  runLifetimeChecker(*LoanPropagation, *MovedLoans, *LiveOrigins, *FactMgr, AC,
                     SemaHelper, LSOpts);

  DEBUG_WITH_TYPE("PrintCFG", Cfg.dump(AC.getASTContext().getLangOpts(),
                                       /*ShowColors=*/true));

  DEBUG_WITH_TYPE("LifetimeFacts",
                  FactMgr->dump(Cfg, AC, LoanPropagation.get()));

  // Debug print facts for a specific function using
  // -debug-only=EnableFilterByFunctionName,YourFunctionNameFoo
  DEBUG_WITH_TYPE("EnableFilterByFunctionName",
                  DebugOnlyFunction(AC, Cfg, *FactMgr, LoanPropagation.get()));
  DEBUG_WITH_TYPE("LiveOrigins",
                  LiveOrigins->dump(llvm::dbgs(), FactMgr->getTestPoints()));
}

void collectLifetimeStats(AnalysisDeclContext &AC, OriginManager &OM,
                          LifetimeSafetyStats &Stats) {
  Stmt *FunctionBody = AC.getBody();
  if (FunctionBody == nullptr)
    return;
  OM.collectMissingOrigins(*FunctionBody, Stats);
}
} // namespace internal

void runLifetimeSafetyAnalysis(AnalysisDeclContext &AC,
                               LifetimeSafetySemaHelper *SemaHelper,
                               const LifetimeSafetyOpts &LSOpts,
                               LifetimeSafetyStats &Stats, bool CollectStats) {
  internal::LifetimeSafetyAnalysis Analysis(AC, SemaHelper, LSOpts);
  Analysis.run();
  if (CollectStats)
    collectLifetimeStats(AC, Analysis.getFactManager().getOriginMgr(), Stats);
}

void inferClassSelfContainment(ASTContext &Ctx) {
  internal::MyChecker C;
  C.TraverseAST(Ctx);
}
} // namespace clang::lifetimes
