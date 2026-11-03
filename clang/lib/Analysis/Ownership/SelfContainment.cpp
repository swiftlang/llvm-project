//===- SelfContainment.cpp - Self-containment inference -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the translation-unit-wide inference of whether C++ types
// are self-contained, for Swift's import of C++ types.
//
//===----------------------------------------------------------------------===//

#include "clang/Analysis/Analyses/Ownership/SelfContainment.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticUtils.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/GraphTraits.h"
#include "llvm/ADT/SCCIterator.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/iterator_range.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/ErrorHandling.h"
#include <algorithm>
#include <cassert>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>
#include <variant>

using namespace clang;
using namespace ownership;
using llvm::DenseMap;
using llvm::SpecificBumpPtrAllocator;

void DestroyedFieldsCollector::onDestructorDestroysField(
    const CXXRecordDecl *Class, const FieldDecl *Field) {
  Map[Class].insert(Field);
}

const llvm::DenseSet<const FieldDecl *> &
DestroyedFieldsCollector::getDestroyedFields(const CXXRecordDecl *Class) const {
  static const llvm::DenseSet<const FieldDecl *> Empty;
  auto It = Map.find(Class);
  return It == Map.end() ? Empty : It->second;
}

namespace {
/// The SelfContainment analysis lattice.
enum class Result {
  TriviallySelfContained, ///< Self-contained classes without any fields.
  SelfContained,          ///< No evidence for being not self-contained.
  Unknown,                ///< The analysis was inconclusive.
  View,                   ///< Evidence found for being not self-contained.
};
} // namespace

[[nodiscard]] static Result join(Result L, Result R) { return std::max(L, R); }

// Users can only annotate self-contained; triviality is only for suggestions.
[[nodiscard]] static Result withoutTriviality(Result Outcome) {
  if (Outcome == Result::TriviallySelfContained)
    return Result::SelfContained;
  return Outcome;
}

[[nodiscard]] static StringRef asString(Result Outcome) {
  switch (Outcome) {
  case Result::TriviallySelfContained:
  case Result::SelfContained:
    return "self-contained";
  case Result::Unknown:
    return "unknown";
  case Result::View:
    return "view";
  }
  llvm_unreachable("unknown Result");
}

static auto hasSwiftAttrAttrEqualTo(StringRef Str) {
  return [=](const SwiftAttrAttr *A) { return A->getAttribute() == Str; };
}
static bool hasSelfContainedAttr(const RecordDecl *D) {
  return llvm::any_of(D->specific_attrs<SwiftAttrAttr>(),
                      hasSwiftAttrAttrEqualTo("Escapable"));
}
static bool hasViewAttr(const RecordDecl *D) {
  return llvm::any_of(D->specific_attrs<SwiftAttrAttr>(),
                      hasSwiftAttrAttrEqualTo("~Escapable"));
}

/// The pattern that an implicit specialization of a class template is
/// instantiated from, or null if \p RD is not such a specialization.
static const CXXRecordDecl *
getImplicitSpecializationPattern(const RecordDecl *RD) {
  const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(RD);
  if (!Spec || Spec->getSpecializationKind() == TSK_ExplicitSpecialization)
    return nullptr;
  return Spec->getSpecializedTemplate()->getTemplatedDecl();
}

static std::optional<Result> getOwnershipAnnotation(const RecordDecl *R) {
  // An implicit specialization only gets the attributes of its template once
  // it's instantiated, but they are already known before that.
  if (const CXXRecordDecl *Pattern = getImplicitSpecializationPattern(R);
      Pattern && !R->getDefinition())
    R = Pattern->getMostRecentDecl();

  if (hasSelfContainedAttr(R))
    return Result::SelfContained;
  if (hasViewAttr(R))
    return Result::View;
  return std::nullopt;
}

/// `SELF_CONTAINED_IF(T1, T2, ...)` expands to
/// `swift_attr("escapable_if:T1, T2, ...")`.
/// Returns the named parameters as written, comma-split and trimmed.
/// Empty when \p D makes no conditional claim.
static SmallVector<StringRef>
conditionalSelfContainedParams(const RecordDecl *D) {
  SmallVector<StringRef> Names;
  for (const auto *A : D->specific_attrs<SwiftAttrAttr>()) {
    StringRef Text = A->getAttribute();
    if (!Text.consume_front("escapable_if:"))
      continue;
    SmallVector<StringRef> Parts;
    Text.split(Parts, ',');
    for (StringRef Part : Parts)
      if (StringRef Name = Part.trim(); !Name.empty())
        Names.push_back(Name);
  }
  return Names;
}

/// The type arguments that a conditional claim resolves to, each paired with
/// the parameter that named it.
/// Only a specialization has arguments to resolve.
/// Names that match no type parameter, or one bound to a non-type argument, are
/// dropped. Malformed claims are reported by ConditionalClaimValidator.
static SmallVector<std::pair<const TemplateTypeParmDecl *, QualType>, 2>
resolveConditionArgs(const RecordDecl *RD, ArrayRef<StringRef> Names) {
  SmallVector<std::pair<const TemplateTypeParmDecl *, QualType>, 2> Args;
  const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(RD);
  if (!Spec)
    return Args;
  const TemplateParameterList *Params =
      Spec->getSpecializedTemplate()->getTemplateParameters();
  const TemplateArgumentList &TArgs = Spec->getTemplateArgs();
  for (StringRef Name : Names)
    for (unsigned I = 0, N = Params->size(); I != N; ++I) {
      const auto *P = dyn_cast<TemplateTypeParmDecl>(Params->getParam(I));
      if (!P || !P->getIdentifier() || P->getName() != Name)
        continue;
      if (I < TArgs.size() && TArgs[I].getKind() == TemplateArgument::Type)
        Args.push_back({P, TArgs[I].getAsType()});
      break;
    }
  return Args;
}

// Return the natural spelling of the field unless it's a lambda, in which case
// use the name of the capture.
static StringRef fieldDisplayName(const FieldDecl *F) {
  const auto *RD = dyn_cast<CXXRecordDecl>(F->getParent());
  if (RD && RD->isLambda()) {
    const LambdaCapture *Cap = RD->getCapture(F->getFieldIndex());
    return Cap->capturesThis() ? "this" : Cap->getCapturedVar()->getName();
  }

  return F->getName();
}

static QualType getElementOrValueTypeSingleStep(QualType T) {
  if (const auto *AT = T->getAsCanonical<ArrayType>())
    return AT->getElementType();
  if (const auto *CT = T->getAsCanonical<ComplexType>())
    return CT->getElementType();
  if (const auto *VT = T->getAsCanonical<VectorType>())
    return VT->getElementType();
  if (const auto *AT = T->getAsCanonical<AtomicType>())
    return AT->getValueType();
  return T->getCanonicalTypeUnqualified();
}
static QualType getTransitiveElementOrValueType(QualType Ty) {
  while (true) {
    QualType Curr = getElementOrValueTypeSingleStep(Ty);
    if (Curr == Ty)
      return Ty;
    Ty = Curr;
  }
}

namespace {
// List of context-rich diagnostic notes.
struct HoldsReferenceField {
  const FieldDecl *Field;
  void report(DiagnosticsEngine &Diags) const;
};

struct HoldsUnmanagedRawPtrField {
  const FieldDecl *Field;
  void report(DiagnosticsEngine &Diags) const;
};

struct DerivesFrom {
  CXXBaseSpecifier Base;
  Result Outcome;

  LLVM_ATTRIBUTE_RETURNS_NONNULL const CXXRecordDecl *asDecl() const {
    return Base.getType()->getAsCXXRecordDecl();
  }

  void report(DiagnosticsEngine &Diags) const;
};

struct HoldsField {
  const FieldDecl *Field;
  const RecordDecl *CheckedRecord;
  Result Outcome;

  void report(DiagnosticsEngine &Diags) const;
};

struct PointsTo {
  const FieldDecl *Field;
  const RecordDecl *Pointee;
  Result Outcome;

  void report(DiagnosticsEngine &Diags) const;
};

struct PointsToOpaque {
  // The order matches the selectors of the note.
  enum Kind { Incomplete, Void, NotInstantiated };

  const FieldDecl *Field;
  QualType Pointee;
  Kind K;

  void report(DiagnosticsEngine &Diags) const;
};

struct NotInstantiatedDestructor {
  const CXXDestructorDecl *Dtor;
  void report(DiagnosticsEngine &Diags) const;
};

/// A SELF_CONTAINED_IF claim decomposed the record into this template argument,
/// which the template parameter \p Param is bound to.
struct DecomposedTemplateArgument {
  const TemplateTypeParmDecl *Param;
  QualType Arg;
  Result Outcome;

  void report(DiagnosticsEngine &Diags) const;
};

struct OpaqueUserDeclaredDestructor {
  const CXXDestructorDecl *Dtor;
  void report(DiagnosticsEngine &Diags) const;
};
} // namespace

// holds {reference|unmanaged raw-pointer} field %
void HoldsReferenceField::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_holds_field)
      << /*reference=*/0 << fieldDisplayName(Field) << SourceRange(Loc);
}

// holds {reference|unmanaged raw-pointer} field %
void HoldsUnmanagedRawPtrField::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_holds_field)
      << /*unmanaged raw-pointer=*/1 << fieldDisplayName(Field)
      << SourceRange(Loc);
}

// How a note spells the outcome of a base, a field, a pointee or a template
// argument type.
// The order matches the selectors of the notes.
// \p R is null if the outcome is not about a record, e.g. a pointer type.
static unsigned spellOutcome(const RecordDecl *R, Result Outcome) {
  enum { Inferred, Annotated, FailedToInfer };
  if (R && getOwnershipAnnotation(R))
    return Annotated;
  return Outcome == Result::Unknown ? FailedToInfer : Inferred;
}

// derives from class % that {was inferred as %|was annotated as %|
// could not be inferred}
void DerivesFrom::report(DiagnosticsEngine &Diags) const {
  // Point at the base-specifier (where the inheritance is expressed),
  // not the base class's own definition.
  SourceLocation Loc = Base.getBaseTypeLoc();
  Diags.Report(Loc, diag::note_type_ownership_derives_from_base_inferred)
      << asDecl() << spellOutcome(asDecl(), Outcome) << asString(Outcome)
      << SourceRange(Loc);
}

// holds field % of type % that {was inferred as %|was annotated as %|
// could not be inferred}
void HoldsField::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_holds_field_inferred)
      << fieldDisplayName(Field) << CheckedRecord
      << spellOutcome(CheckedRecord, Outcome) << asString(Outcome)
      << SourceRange(Loc);
}

// holds pointer field % to type % that {was inferred as %|was annotated as %|
// could not be inferred}
void PointsTo::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_points_to_inferred)
      << fieldDisplayName(Field) << Pointee << spellOutcome(Pointee, Outcome)
      << asString(Outcome) << SourceRange(Loc);
}

// holds pointer field % to {incomplete type %|opaque type %|
// type % that is not instantiated in this translation unit}
void PointsToOpaque::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_points_to_opaque)
      << fieldDisplayName(Field) << Pointee << K << SourceRange(Loc);
}

// decomposed into template argument % of type % that {was inferred as %|was
// annotated as %|could not be inferred}
void DecomposedTemplateArgument::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Param->getLocation();
  const RecordDecl *ArgRecord =
      getTransitiveElementOrValueType(Arg)->getAsRecordDecl();
  Diags.Report(Loc, diag::note_type_ownership_decomposed_template_argument)
      << Param << Arg << spellOutcome(ArgRecord, Outcome) << asString(Outcome)
      << SourceRange(Loc);
}

// destructor was not instantiated for this specialization
void NotInstantiatedDestructor::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Dtor->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_not_instantiated_dtor)
      << SourceRange(Loc);
}

// declares a destructor whose body is not visible
void OpaqueUserDeclaredDestructor::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Dtor->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_opaque_dtor) << SourceRange(Loc);
}

namespace {
class Note {
public:
  /*implicit*/ Note(HoldsReferenceField R) : Data{std::move(R)} {}
  /*implicit*/ Note(HoldsUnmanagedRawPtrField R) : Data{std::move(R)} {}
  /*implicit*/ Note(DerivesFrom R) : Data{std::move(R)} {}
  /*implicit*/ Note(HoldsField R) : Data{std::move(R)} {}
  /*implicit*/ Note(PointsTo R) : Data{std::move(R)} {}
  /*implicit*/ Note(PointsToOpaque R) : Data{std::move(R)} {}
  /*implicit*/ Note(DecomposedTemplateArgument R) : Data{std::move(R)} {}
  /*implicit*/ Note(NotInstantiatedDestructor R) : Data{std::move(R)} {}
  /*implicit*/ Note(OpaqueUserDeclaredDestructor R) : Data{std::move(R)} {}

  void emitNotes(DiagnosticsEngine &Diags) const {
    std::visit([&](const auto &Item) { Item.report(Diags); }, Data);
  }

private:
  std::variant<HoldsReferenceField, HoldsUnmanagedRawPtrField, DerivesFrom,
               HoldsField, PointsTo, PointsToOpaque, DecomposedTemplateArgument,
               NotInstantiatedDestructor, OpaqueUserDeclaredDestructor>
      Data;
};
} // namespace

static void emitNotes(DiagnosticsEngine &Diags, ArrayRef<Note> Reasons) {
  for (const Note &R : Reasons)
    R.emitNotes(Diags);
}

namespace {
struct State {
  Result Outcome = Result::TriviallySelfContained;
  SmallVector<Note> Notes;

  void join(Result Other) & { Outcome = ::join(Outcome, Other); }

  /// Join the outcome of \p Other, keeping only the notes of the contributions
  /// as bad as the joined outcome.
  /// Self-contained outcomes keep no notes, as there is nothing to explain.
  void join(State &&Other) & {
    // A better contribution doesn't explain the outcome.
    if (Other.Outcome < Outcome)
      return;

    // A worse contribution makes our notes irrelevant.
    if (Other.Outcome > Outcome) {
      Outcome = Other.Outcome;
      Notes.clear();
    }

    if (Outcome >= Result::Unknown) {
      Notes.reserve(Notes.size() + Other.Notes.size());
      llvm::move(Other.Notes, std::back_inserter(Notes));
    }
  }

  void addNote(Note &&N) & { Notes.emplace_back(std::move(N)); }
};
} // namespace

/// Look through every level of pointers and of element or value types.
/// E.g. for `T *const (*)[4]` this yields `T`.
static QualType getTransitivePointeeType(QualType Ty) {
  while (true) {
    QualType T = getTransitiveElementOrValueType(Ty);
    if (!T->isPointerType() || T->isFunctionPointerType())
      return T;
    Ty = T->getPointeeType();
  }
}

/// Whether \p RD is an implicit specialization of a class template that has a
/// definition, so it could have been instantiated, but wasn't.
static bool isUninstantiatedSpecialization(const RecordDecl *RD) {
  const CXXRecordDecl *Pattern = getImplicitSpecializationPattern(RD);
  return Pattern && Pattern->hasDefinition();
}

namespace {
/// A dependency of a record on the outcome of another, unannotated record.
struct Edge {
  /// How the dependency is expressed.
  struct ViaBase {
    const CXXBaseSpecifier *Spec;
  };
  struct ViaField {
    const FieldDecl *Field;
  };
  struct ViaPointee {
    const FieldDecl *Field;
  };
  struct ViaTemplateArgument {
    const TemplateTypeParmDecl *Param;
    QualType Arg;
  };

  std::variant<ViaBase, ViaField, ViaPointee, ViaTemplateArgument> Via;
  const RecordDecl *Target; ///< The definition we depend on.

  Note makeNote(Result Outcome) const {
    return std::visit(
        llvm::makeVisitor(
            [&](ViaBase B) -> Note { return DerivesFrom{*B.Spec, Outcome}; },
            [&](ViaField F) -> Note {
              return HoldsField{F.Field, Target, Outcome};
            },
            [&](ViaPointee P) -> Note {
              return PointsTo{P.Field, Target, Outcome};
            },
            [&](ViaTemplateArgument A) -> Note {
              return DecomposedTemplateArgument{A.Param, A.Arg, Outcome};
            }),
        Via);
  }
};

/// A record decomposes into an ordered list of contributions:
/// either a constant one, or one that depends on the outcome of another record.
using Item = std::variant<State, Edge>;
} // namespace

static SmallVector<Item> decompose(const RecordDecl *Def,
                                   const DestroyedFieldsCollector *Collector);

namespace {
/// The records that a record transitively depends on, for finding their
/// strongly connected components with llvm::scc_iterator. Records are only
/// decomposed when first reached, and finished records are left out.
class DependencyGraph {
public:
  struct RecordNode {
    DependencyGraph &Graph;
    const RecordDecl *Def;
    SmallVector<Item> Items;
    /// The unfinished records this one depends on, computed when first asked.
    std::optional<SmallVector<RecordNode *>> Deps;
  };

  DependencyGraph(const RecordDecl *Root,
                  const DestroyedFieldsCollector *Collector,
                  const DenseMap<const RecordDecl *, State> &Finished)
      : Collector{Collector}, Finished{Finished}, Root{getOrCreate(Root)} {}

  RecordNode *getRoot() const { return Root; }

  ArrayRef<RecordNode *> getDeps(RecordNode *N) {
    if (!N->Deps) {
      SmallVector<RecordNode *> Deps;
      for (const Item &I : N->Items) {
        const auto *E = std::get_if<Edge>(&I);
        if (E && !Finished.contains(E->Target)) {
          Deps.push_back(getOrCreate(E->Target));
        }
      }
      N->Deps = std::move(Deps);
    }
    return *N->Deps;
  }

private:
  RecordNode *getOrCreate(const RecordDecl *Def) {
    auto [It, Inserted] = Nodes.try_emplace(Def);
    if (Inserted) {
      It->second = new (Allocator.Allocate())
          RecordNode{*this, Def, decompose(Def, Collector), std::nullopt};
    }
    return It->second;
  }

  const DestroyedFieldsCollector *Collector;
  const DenseMap<const RecordDecl *, State> &Finished;
  SpecificBumpPtrAllocator<RecordNode> Allocator;
  DenseMap<const RecordDecl *, RecordNode *> Nodes;
  RecordNode *Root;
};
} // namespace

template <> struct llvm::GraphTraits<DependencyGraph *> {
  using NodeRef = DependencyGraph::RecordNode *;
  using ChildIteratorType = ArrayRef<NodeRef>::iterator;

  static NodeRef getEntryNode(DependencyGraph *G) { return G->getRoot(); }
  static ChildIteratorType child_begin(NodeRef N) {
    return N->Graph.getDeps(N).begin();
  }
  static ChildIteratorType child_end(NodeRef N) {
    return N->Graph.getDeps(N).end();
  }
};

namespace {
/// Reports the hard errors of a malformed SELF_CONTAINED_IF claim.
/// It doesn't visit template instantiations, so it sees only the written
/// declarations, and each error is reported once at the definition.
class ConditionalClaimValidator final : public DynamicRecursiveASTVisitor {
public:
  explicit ConditionalClaimValidator(DiagnosticsEngine &Diags) : Diags(Diags) {
    ShouldVisitTemplateInstantiations = false;
  }

  bool VisitCXXRecordDecl(CXXRecordDecl *R) final;

private:
  DiagnosticsEngine &Diags;
};
} // namespace

bool ConditionalClaimValidator::VisitCXXRecordDecl(CXXRecordDecl *R) {
  if (!R->isThisDeclarationADefinition())
    return true;

  // A specialization only inherits the claim of its template, which is
  // validated on its own.
  if (isa<ClassTemplateSpecializationDecl>(R) &&
      !isa<ClassTemplatePartialSpecializationDecl>(R))
    return true;

  SmallVector<StringRef> Names = conditionalSelfContainedParams(R);
  if (Names.empty())
    return true;

  // The names refer to template parameters, so the claim needs a template.
  // A partial specialization is a template with parameters of its own, but it
  // has no described class template.
  const TemplateParameterList *Params = nullptr;
  if (const ClassTemplateDecl *CTD = R->getDescribedClassTemplate())
    Params = CTD->getTemplateParameters();
  else if (const auto *PS = dyn_cast<ClassTemplatePartialSpecializationDecl>(R))
    Params = PS->getTemplateParameters();

  if (!Params) {
    Diags.Report(R->getLocation(),
                 diag::err_type_ownership_escapable_if_not_template);
    return true;
  }

  for (StringRef Name : Names) {
    bool Found = llvm::any_of(*Params, [&](const NamedDecl *P) {
      return isa<TemplateTypeParmDecl>(P) && P->getIdentifier() &&
             P->getName() == Name;
    });
    if (!Found)
      Diags.Report(R->getLocation(),
                   diag::err_type_ownership_escapable_if_unknown_param)
          << Name;
  }
  return true;
}

namespace {
class SelfContainmentAnalysis final : public DynamicRecursiveASTVisitor {
public:
  SelfContainmentAnalysis(DiagnosticsEngine &Diags,
                          const DestroyedFieldsCollector *Collector)
      : Diags(Diags), Collector(Collector) {
    ShouldVisitTemplateInstantiations = true;
    ShouldWalkTypesOfTypeLocs = false;
    ShouldVisitImplicitCode = true;
    ShouldVisitLambdaBody = true;
  }

  /// Diagnose annotations that mismatch with the inference.
  /// \p R may be just a declaration, but only definitions will be inferred.
  bool VisitRecordDecl(RecordDecl *R) final;

private:
  using RecordNode = DependencyGraph::RecordNode;

  /// Report the inference outcome as a warning or a warning about failed
  /// inference.
  void reportSuggestionOrFailure(const RecordDecl *Def, const State &Res);

  /// The contribution of \p I, whose dependency must be final already.
  /// Constant contributions are only used once, so they are moved out.
  State resolve(Item &I) const;

  /// Report the final outcome of \p Def and cache it.
  void finalize(const RecordDecl *Def, State &&Final);

  /// Assign the final outcome to the members of a strongly connected
  /// component, then cache and report them.
  void finalizeSCC(ArrayRef<RecordNode *> Members);

  /// Infer from the definition \p Def and report the outcome.
  /// The result is cached, so each record is inferred and reported only once.
  const State &inferDefinition(const RecordDecl *Def);

  DiagnosticsEngine &Diags;

  /// The fields each destructor was seen to destroy, or null if the lifetime
  /// safety analysis did not run.
  const DestroyedFieldsCollector *Collector;

  /// The final inference result of each record definition we have seen.
  DenseMap<const RecordDecl *, State> Cache;
};
} // namespace

bool SelfContainmentAnalysis::VisitRecordDecl(RecordDecl *R) {
  if (R->isDependentContext())
    return true;

  if (!R->isThisDeclarationADefinition())
    return true;

  // Anonymous structs and unions are not types on their own.
  // Their members are inferred as members of the enclosing record.
  if (R->isAnonymousStructOrUnion())
    return true;

  // Always infer (even if the record has an attribute) to look for mismatches.
  const State &InferenceResult = inferDefinition(R);

  // The inference was inconclusive.
  if (InferenceResult.Outcome == Result::Unknown)
    return true;

  std::optional<Result> Annotation = getOwnershipAnnotation(R);

  // No explicit attribute to check against.
  if (!Annotation.has_value())
    return true;

  // The annotation matches the inference.
  if (Annotation.value() == withoutTriviality(InferenceResult.Outcome))
    return true;

  unsigned MismatchDiagID = diag::warn_type_ownership_annotation_mismatch;
  SourceLocation Loc = R->getLocation();
  if (!IsDiagEnabledExcludingWeverything(Diags, MismatchDiagID, Loc))
    return true;

  Diags.Report(Loc, MismatchDiagID)
      << R << SourceRange(Loc) << asString(Annotation.value())
      << asString(InferenceResult.Outcome);
  emitNotes(Diags, InferenceResult.Notes);
  return true;
}

void SelfContainmentAnalysis::reportSuggestionOrFailure(const RecordDecl *Def,
                                                        const State &Res) {
  unsigned DiagID;
  switch (Res.Outcome) {
  case Result::TriviallySelfContained:
    DiagID = diag::warn_type_ownership_suggest_trivially_self_contained;
    break;
  case Result::SelfContained:
    DiagID = diag::warn_type_ownership_suggest_self_contained;
    break;
  case Result::Unknown:
    DiagID = diag::warn_type_ownership_could_not_infer_self_containment;
    break;
  case Result::View:
    DiagID = diag::warn_type_ownership_suggest_view;
    break;
  }

  SourceLocation Loc = Def->getLocation();
  if (!IsDiagEnabledExcludingWeverything(Diags, DiagID, Loc))
    return;

  Diags.Report(Loc, DiagID) << Def << SourceRange(Loc);
  emitNotes(Diags, Res.Notes);
}

/// Add the dependency \p E on a use of its target.
/// Uses take the annotation of the target as a constant if there is one.
/// Definitions are always inferred, to check against their annotation.
static void addEdge(SmallVectorImpl<Item> &Items, Edge E) {
  assert(E.Target->isThisDeclarationADefinition());

  // If the target is annotated, trust that for the current use.
  if (std::optional<Result> Trusted = getOwnershipAnnotation(E.Target)) {
    Items.emplace_back(State{*Trusted, {E.makeNote(*Trusted)}});
    return;
  }
  Items.emplace_back(std::move(E));
}

/// Add the contribution of what the raw-pointer field \p F points to.
static void addPointee(SmallVectorImpl<Item> &Items, const FieldDecl *F) {
  QualType Ty = getTransitivePointeeType(F->getType());

  // A type-erased pointee could be anything.
  if (Ty->isVoidType()) {
    Items.emplace_back(
        State{Result::Unknown, {PointsToOpaque{F, Ty, PointsToOpaque::Void}}});
    return;
  }

  // Only records can contribute anything else.
  const RecordDecl *RD = Ty->getAsRecordDecl();
  if (!RD)
    return;

  if (const RecordDecl *Def = RD->getDefinition()) {
    addEdge(Items, Edge{Edge::ViaPointee{F}, Def});
    return;
  }

  // We can't look into the pointee, but we can still trust its annotation.
  const RecordDecl *Latest = RD->getMostRecentDecl();
  if (std::optional<Result> Trusted = getOwnershipAnnotation(Latest)) {
    Items.emplace_back(State{*Trusted, {PointsTo{F, Latest, *Trusted}}});
    return;
  }

  // An opaque pointee can't be assumed self-contained.
  PointsToOpaque::Kind K = isUninstantiatedSpecialization(RD)
                               ? PointsToOpaque::NotInstantiated
                               : PointsToOpaque::Incomplete;
  Items.emplace_back(State{Result::Unknown, {PointsToOpaque{F, Ty, K}}});
}

/// Decompose the fields of \p Def, including those of anonymous records.
/// Raw-pointer fields are only gathered into \p RawPointerFields.
/// Whether they are managed is decided by handleRawPointerFields().
static void
decomposeFields(const RecordDecl *Def, SmallVectorImpl<Item> &Items,
                SmallVectorImpl<const FieldDecl *> &RawPointerFields) {
  for (const auto *F : Def->fields()) {
    // The members of anonymous records are managed by this record.
    if (F->isAnonymousStructOrUnion()) {
      const RecordDecl *Anon = F->getType()->getAsRecordDecl()->getDefinition();
      decomposeFields(Anon, Items, RawPointerFields);
      continue;
    }

    QualType Ty = getTransitiveElementOrValueType(F->getType());

    // Reference fields are not self-contained.
    if (Ty->isReferenceType() && !Ty->isFunctionReferenceType()) {
      Items.emplace_back(State{Result::View, {HoldsReferenceField{F}}});
      continue;
    }

    // Pointer fields might or might not be self-contained.
    // It depends on whether they are properly managed, so check them later.
    if (Ty->isPointerType() && !Ty->isFunctionPointerType()) {
      RawPointerFields.push_back(F);
      continue;
    }

    // Handle record fields.
    if (const auto *FieldRec = Ty->getAsRecordDecl())
      addEdge(Items, Edge{Edge::ViaField{F}, FieldRec->getDefinition()});
  }
}

static bool hasDefaultedDestructor(const CXXDestructorDecl *Dtor) {
  const auto *Def = cast_or_null<CXXDestructorDecl>(Dtor->getDefinition());
  return Def && Def->isDefaulted();
}

/// Check each raw-pointer field and decide if any of them are left unmanaged
/// by the destructor.
/// A managed field doesn't contribute anything on its own: what it points to is
/// decomposed separately.
static State
handleRawPointerFields(const RecordDecl *Def,
                       ArrayRef<const FieldDecl *> RawPointerFields,
                       const DestroyedFieldsCollector *Collector) {
  assert(Def->isThisDeclarationADefinition());

  // If we don't have any fields to manage, then preserve the current outcome.
  if (RawPointerFields.empty())
    return State{};

  // Note why they are left unmanaged first, if it's not evident, then the
  // fields.
  auto WithUnmanagedFields = [&](Result Outcome, std::optional<Note> Why = {}) {
    State Res{Outcome, /*Notes=*/{}};
    if (Why)
      Res.addNote(std::move(*Why));
    for (const FieldDecl *F : RawPointerFields)
      Res.addNote(HoldsUnmanagedRawPtrField{F});
    return Res;
  };

  // Plain classes can't manage memory, thus their fields are left unmanaged.
  const CXXRecordDecl *CXXDef = dyn_cast<CXXRecordDecl>(Def);
  if (!CXXDef)
    return WithUnmanagedFields(Result::View);

  // Classes without destructors also can't manage memory.
  const CXXDestructorDecl *Dtor = CXXDef->getDestructor();
  if (!Dtor)
    return WithUnmanagedFields(Result::View);

  // Implicit, defaulted or deleted destructor: the raw pointer fields are
  // unmanaged.
  if (!CXXDef->hasUserDeclaredDestructor() || hasDefaultedDestructor(Dtor) ||
      Dtor->isDeleted()) {
    return WithUnmanagedFields(Result::View);
  }

  // If the dtor body is present, check if it destroys the raw-pointer fields.
  if (Dtor->getBody()) {
    // Without the lifetime safety analysis, we can't tell what the body does.
    if (!Collector)
      return WithUnmanagedFields(Result::Unknown);

    const llvm::DenseSet<const FieldDecl *> &Destroyed =
        Collector->getDestroyedFields(CXXDef);
    State Res;
    for (const FieldDecl *F : RawPointerFields) {
      if (Destroyed.contains(F))
        continue;
      Res.join(State{Result::View, {HoldsUnmanagedRawPtrField{F}}});
    }
    return Res;
  }

  // Limitation: Template classes may not instantiate the dtor of the class when
  // that is not used in the current TU. It may still have a body.
  if (const FunctionDecl *Pattern = Dtor->getTemplateInstantiationPattern();
      Pattern && Pattern->hasBody()) {
    // For now, let's track these instances with NotInstantiatedDestructor.
    return WithUnmanagedFields(Result::Unknown,
                               NotInstantiatedDestructor{Dtor});
  }

  // Limitation: We can't check if the user-declared opaque dtor destroys the
  // raw-pointer fields.
  return WithUnmanagedFields(Result::Unknown,
                             OpaqueUserDeclaredDestructor{Dtor});
}

/// Decompose a SELF_CONTAINED_IF claim of \p Def into the template arguments it
/// names, instead of its bases and fields.
/// The author takes responsibility for the storage of the container, so only
/// the element types are left to classify: a reference or raw pointer is a view
/// (a container of borrowed pointers), a record is inferred, and anything else
/// is trivially self-contained.
/// Returns false if there is no claim, or it names no type argument.
/// Malformed claims are reported by ConditionalClaimValidator.
static bool decomposeConditionalClaim(const RecordDecl *Def,
                                      SmallVectorImpl<Item> &Items) {
  SmallVector<StringRef> Names = conditionalSelfContainedParams(Def);
  if (Names.empty())
    return false;

  auto Args = resolveConditionArgs(Def, Names);
  if (Args.empty())
    return false;

  // A container is not an empty POD.
  Items.emplace_back(State{Result::SelfContained, {}});

  for (const auto &ParamAndArg : Args) {
    const TemplateTypeParmDecl *Param = ParamAndArg.first;
    QualType Arg = ParamAndArg.second;
    QualType Ty = getTransitiveElementOrValueType(Arg);
    auto Constant = [&](Result Outcome) {
      Items.emplace_back(
          State{Outcome, {DecomposedTemplateArgument{Param, Arg, Outcome}}});
    };

    if ((Ty->isReferenceType() && !Ty->isFunctionReferenceType()) ||
        (Ty->isPointerType() && !Ty->isFunctionPointerType())) {
      Constant(Result::View);
      continue;
    }

    const RecordDecl *RD = Ty->getAsRecordDecl();
    if (!RD) {
      Constant(Result::TriviallySelfContained);
      continue;
    }

    // The argument may be incomplete, unlike a base or a field.
    if (const RecordDecl *ArgDef = RD->getDefinition()) {
      addEdge(Items, Edge{Edge::ViaTemplateArgument{Param, Arg}, ArgDef});
      continue;
    }
    Constant(getOwnershipAnnotation(RD->getMostRecentDecl())
                 .value_or(Result::Unknown));
  }
  return true;
}

/// Decompose the definition \p Def into its contributions, in the order of
/// bases, fields, the raw-pointer verdict, then the pointees.
/// This doesn't infer other records.
static SmallVector<Item> decompose(const RecordDecl *Def,
                                   const DestroyedFieldsCollector *Collector) {
  assert(Def->isThisDeclarationADefinition());
  SmallVector<Item> Items;

  if (decomposeConditionalClaim(Def, Items))
    return Items;

  // Decompose into the base classes.
  if (const auto *Class = dyn_cast<CXXRecordDecl>(Def)) {
    for (const CXXBaseSpecifier &BaseSpec : Class->bases()) {
      const CXXRecordDecl *Base =
          BaseSpec.getType()->getAsCXXRecordDecl()->getDefinition();
      addEdge(Items, Edge{Edge::ViaBase{&BaseSpec}, Base});
    }
  }

  // We only want to mark a class trivially self-contained if it has no fields.
  if (!Def->field_empty())
    Items.emplace_back(State{Result::SelfContained, {}});

  // Decompose into the fields.
  SmallVector<const FieldDecl *> RawPointerFields;
  decomposeFields(Def, Items, RawPointerFields);

  // Check each raw-pointer field if they are managed by the destructor.
  Items.emplace_back(handleRawPointerFields(Def, RawPointerFields, Collector));

  // Either way, our outcome is at least as bad as the pointees'.
  for (const FieldDecl *F : RawPointerFields)
    addPointee(Items, F);
  return Items;
}

State SelfContainmentAnalysis::resolve(Item &I) const {
  if (auto *S = std::get_if<State>(&I))
    return std::move(*S);
  const Edge &E = std::get<Edge>(I);
  Result Outcome = Cache.at(E.Target).Outcome;
  // Self-contained outcomes keep no notes, so don't make any.
  if (Outcome < Result::Unknown)
    return State{Outcome, {}};
  return State{Outcome, {E.makeNote(Outcome)}};
}

void SelfContainmentAnalysis::finalize(const RecordDecl *Def, State &&Final) {
  reportSuggestionOrFailure(Def, Final);
  [[maybe_unused]] bool Inserted =
      Cache.try_emplace(Def, std::move(Final)).second;
  assert(Inserted);
}

void SelfContainmentAnalysis::finalizeSCC(ArrayRef<RecordNode *> Members) {
  // Most records are not part of a cycle, so don't pay for the cycle handling.
  if (Members.size() == 1) {
    RecordNode *N = Members.front();
    State Final;
    for (Item &I : N->Items) {
      // A self-reference adds nothing to the outcome, nor a note.
      const auto *E = std::get_if<Edge>(&I);
      if (!E || E->Target != N->Def)
        Final.join(resolve(I));
    }
    finalize(N->Def, std::move(Final));
    return;
  }

  DenseMap<const RecordDecl *, unsigned> IndexOf;
  for (auto [Index, M] : llvm::enumerate(Members))
    IndexOf.try_emplace(M->Def, Index);

  auto IsInSCC = [&IndexOf](const Item &I) {
    const auto *E = std::get_if<Edge>(&I);
    return E && IndexOf.contains(E->Target);
  };

  // The outcome is a join over everything reachable, so every member of an
  // SCC shares the same outcome: the join of the local outcomes, which ignore
  // the dependencies within the SCC.
  // This is the greatest fixed point (coinduction): a dependency cycle alone
  // never makes a record less self-contained. Every true cycle goes through
  // a pointer field, so it can't be trivially self-contained either.
  SmallVector<State> Locals(Members.size());
  Result SCCOutcome = Result::TriviallySelfContained;
  for (auto [N, Local] : llvm::zip_equal(Members, Locals)) {
    for (Item &I : llvm::make_filter_range(N->Items, std::not_fn(IsInSCC)))
      Local.join(resolve(I));
    SCCOutcome = join(SCCOutcome, Local.Outcome);
  }

  // The members whose own reasons explain the outcome are its causes.
  // Everyone else only points at the members that are closer to a cause,
  // otherwise they would list every member they depend on.
  // Every member reaches a cause, as the SCC is strongly connected.
  SmallVector<SmallVector<unsigned>> Dependents(Members.size());
  for (auto [Index, N] : llvm::enumerate(Members))
    for (const Item &I : llvm::make_filter_range(N->Items, IsInSCC))
      Dependents[IndexOf.at(std::get<Edge>(I).Target)].push_back(Index);

  constexpr unsigned Unreached = std::numeric_limits<unsigned>::max();
  SmallVector<unsigned> DistanceToCause(Members.size(), Unreached);
  SmallVector<unsigned> Worklist;
  for (auto [Index, Local] : llvm::enumerate(Locals)) {
    if (Local.Outcome == SCCOutcome) {
      DistanceToCause[Index] = 0;
      Worklist.push_back(Index);
    }
  }
  for (size_t I = 0; I < Worklist.size(); ++I) {
    for (unsigned Dependent : Dependents[Worklist[I]]) {
      if (DistanceToCause[Dependent] == Unreached) {
        DistanceToCause[Dependent] = DistanceToCause[Worklist[I]] + 1;
        Worklist.push_back(Dependent);
      }
    }
  }

  for (auto [Index, N, Final] : llvm::enumerate(Members, Locals)) {
    // Only explain the outcome by the other members if our own reasons don't
    // already do. A self-reference never explains it.
    if (Final.Outcome < SCCOutcome) {
      for (const Item &I : llvm::make_filter_range(N->Items, IsInSCC)) {
        const Edge &E = std::get<Edge>(I);
        if (DistanceToCause[IndexOf.at(E.Target)] + 1 == DistanceToCause[Index])
          Final.join(State{SCCOutcome, {E.makeNote(SCCOutcome)}});
      }
    }
    Final.join(SCCOutcome);
    finalize(N->Def, std::move(Final));
  }
}

const State &SelfContainmentAnalysis::inferDefinition(const RecordDecl *Def) {
  assert(Def->isThisDeclarationADefinition());
  assert(!Def->isAnonymousStructOrUnion() &&
         "anonymous records are inferred as part of the enclosing record");

  if (auto It = Cache.find(Def); It != Cache.end())
    return It->second;

  DependencyGraph Graph{Def, Collector, Cache};

  // The components come in post-order, so every dependency outside of a
  // component is finished by the time we get to it.
  for (auto SCC : make_range(llvm::scc_begin(&Graph), llvm::scc_end(&Graph)))
    finalizeSCC(SCC);

  return Cache.at(Def);
}

void ownership::inferClassSelfContainment(
    ASTContext &Ctx, const DestroyedFieldsCollector *Collector) {
  ConditionalClaimValidator{Ctx.getDiagnostics()}.TraverseAST(Ctx);
  SelfContainmentAnalysis{Ctx.getDiagnostics(), Collector}.TraverseAST(Ctx);
}

bool ownership::shouldRunSelfContainmentInference(
    const DiagnosticsEngine &Diags) {
  constexpr unsigned DiagIDs[] = {
      diag::warn_type_ownership_suggest_trivially_self_contained,
      diag::warn_type_ownership_suggest_self_contained,
      diag::warn_type_ownership_suggest_view,
      diag::warn_type_ownership_could_not_infer_self_containment,
      diag::warn_type_ownership_annotation_mismatch};
  // Don't enable this via -Weverything - see rdar://190623069.
  for (unsigned DiagID : DiagIDs)
    if (IsDiagEnabledExcludingWeverything(Diags, DiagID, SourceLocation()))
      return true;
  return false;
}
