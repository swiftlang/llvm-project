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
#include "clang/AST/TypeOrdering.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/DiagnosticUtils.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseMapInfoVariant.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/GraphTraits.h"
#include "llvm/ADT/SCCIterator.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"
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

/// <swift/bridging.h> spells the conditional annotation as
/// `SWIFT_SELF_CONTAINED_IF(T1, T2, ...)`, which expands to
/// `swift_attr("escapable_if:T1, T2, ...")`.
/// Returns the named parameters as written, comma-split and trimmed.
/// Empty when \p D has no conditional annotation, or it names nothing.
static SmallVector<StringRef>
conditionalSelfContainedParams(const RecordDecl *D) {
  auto Trim = [](StringRef Part) { return Part.trim(); };
  auto NotEmpty = std::not_fn(&StringRef::empty);

  // An implicit specialization only gets the attributes of its template once
  // it's instantiated, but they are already known before that.
  if (const CXXRecordDecl *Pattern = getImplicitSpecializationPattern(D);
      Pattern && !D->getDefinition())
    D = Pattern->getMostRecentDecl();

  SmallVector<StringRef> Names;
  for (const auto *A : D->specific_attrs<SwiftAttrAttr>()) {
    StringRef Text = A->getAttribute();
    if (!Text.consume_front("escapable_if:"))
      continue;
    auto Trimmed = map_range(split(Text, ','), Trim);
    llvm::append_range(Names, llvm::make_filter_range(Trimmed, NotEmpty));
  }
  return Names;
}

static bool hasSelfContainedIf(const RecordDecl *D) {
  return llvm::any_of(D->specific_attrs<SwiftAttrAttr>(),
                      [](const SwiftAttrAttr *A) {
                        return A->getAttribute().starts_with("escapable_if:");
                      });
}

/// The template parameters that the conditional annotation of \p Spec names,
/// and the arguments bound to them.
/// A partial specialization has parameters of its own.
static std::pair<const TemplateParameterList *, const TemplateArgumentList *>
getSelfContainedIfParamsAndArgs(const ClassTemplateSpecializationDecl *Spec) {
  auto From = Spec->getSpecializedTemplateOrPartial();
  if (const auto *PS = dyn_cast<ClassTemplatePartialSpecializationDecl *>(From))
    return {PS->getTemplateParameters(), &Spec->getTemplateInstantiationArgs()};
  return {cast<ClassTemplateDecl *>(From)->getTemplateParameters(),
          &Spec->getTemplateArgs()};
}

static const TemplateTypeParmDecl *
findSelfContainedIfTypeParam(const TemplateParameterList &Params,
                             StringRef Name) {
  auto TypeParams = llvm::make_isa_range<TemplateTypeParmDecl>(Params);
  auto It = llvm::find_if(TypeParams, [&](const TemplateTypeParmDecl *P) {
    return P->getName() == Name;
  });
  return It == TypeParams.end() ? nullptr : *It;
}

namespace {
/// Reports malformed conditional annotations.
/// Every instantiation inherits the attribute of its pattern, so each mistake
/// is reported once, where it's written.
class SelfContainedIfReporter {
public:
  explicit SelfContainedIfReporter(DiagnosticsEngine &Diags) : Diags(Diags) {}

  void reportNotATemplate(const RecordDecl *RD) {
    report(RD, diag::warn_type_ownership_escapable_if_not_template);
  }
  void reportEmpty(const RecordDecl *RD) {
    report(RD, diag::warn_type_ownership_escapable_if_empty);
  }
  /// \p Name matches no type parameter in \p Params.
  void reportUnknownParam(const RecordDecl *RD, StringRef Name,
                          const TemplateParameterList &Params) {
    bool NamesOtherParam = llvm::any_of(
        Params, [&](const NamedDecl *P) { return P->getName() == Name; });
    report(RD, diag::warn_type_ownership_escapable_if_unknown_param, Name,
           NamesOtherParam);
  }

private:
  void report(const RecordDecl *RD, unsigned DiagID, StringRef Name = {},
              std::optional<unsigned> Select = std::nullopt);

  DiagnosticsEngine &Diags;
  llvm::DenseSet<std::pair<const RecordDecl *, StringRef>> Reported;
};
} // namespace

void SelfContainedIfReporter::report(const RecordDecl *RD, unsigned DiagID,
                                     StringRef Name,
                                     std::optional<unsigned> Select) {
  // An uninstantiated specialization doesn't know where its attribute is
  // written, so only definitions report.
  if (!RD->isThisDeclarationADefinition())
    return;

  const RecordDecl *Written = RD;
  if (const auto *Class = dyn_cast<CXXRecordDecl>(RD)) {
    if (const CXXRecordDecl *Pattern = Class->getTemplateInstantiationPattern())
      Written = Pattern;
  }
  if (!Reported.insert({Written, Name}).second)
    return;

  SourceLocation Loc = Written->getLocation();
  if (!IsDiagEnabledExcludingWeverything(Diags, DiagID, Loc))
    return;
  auto Diag = Diags.Report(Loc, DiagID);
  if (!Name.empty())
    Diag << Name;
  if (Select)
    Diag << *Select;
}

using SelfContainedIfArgs =
    SmallVector<std::pair<const TemplateTypeParmDecl *, QualType>, 2>;

/// The type arguments that the conditional annotation of \p RD resolves to,
/// each paired with the parameter that named it.
/// A parameter pack resolves to each of its elements.
/// Names that match no type parameter are reported to \p Reporter if given,
/// and dropped.
/// No arguments if no name resolves, as then it makes no claim.
static std::optional<SelfContainedIfArgs>
resolveSelfContainedIfArgs(const RecordDecl *RD, ArrayRef<StringRef> Names,
                           SelfContainedIfReporter *Reporter) {
  if (Names.empty()) {
    if (Reporter && hasSelfContainedIf(RD))
      Reporter->reportEmpty(RD);
    return std::nullopt;
  }
  const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(RD);
  if (!Spec) {
    if (Reporter)
      Reporter->reportNotATemplate(RD);
    return std::nullopt;
  }
  auto [Params, TArgs] = getSelfContainedIfParamsAndArgs(Spec);
  std::optional<SelfContainedIfArgs> Args;
  for (StringRef Name : Names) {
    const TemplateTypeParmDecl *P = findSelfContainedIfTypeParam(*Params, Name);
    if (!P) {
      if (Reporter)
        Reporter->reportUnknownParam(RD, Name, *Params);
      continue;
    }
    if (!Args)
      Args.emplace();
    const TemplateArgument &Arg = TArgs->get(P->getIndex());
    ArrayRef<TemplateArgument> Elements =
        Arg.getKind() == TemplateArgument::Pack ? Arg.getPackAsArray() : Arg;
    for (const TemplateArgument &E : Elements)
      Args->emplace_back(P, E.getAsType());
  }
  return Args;
}

/// Whether uses of \p RD trust its conditional annotation, because it names
/// some of its template parameters.
static bool hasTrustedSelfContainedIf(const RecordDecl *RD) {
  SmallVector<StringRef> Names = conditionalSelfContainedParams(RD);
  return resolveSelfContainedIfArgs(RD, Names, /*Reporter=*/nullptr)
      .has_value();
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

/// The conditional annotation decomposed the record into this template
/// argument, which the template parameter \p Param is bound to.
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
  enum { Inferred, Annotated, FailedToInfer, AnnotatedConditionally };
  if (R && getOwnershipAnnotation(R))
    return Annotated;
  if (R && hasTrustedSelfContainedIf(R))
    return AnnotatedConditionally;
  return Outcome == Result::Unknown ? FailedToInfer : Inferred;
}

// derives from class % that {was inferred as %|was annotated as %|
// could not be inferred|was annotated as 'self-contained' if its template
// arguments are}
void DerivesFrom::report(DiagnosticsEngine &Diags) const {
  // Point at the base-specifier (where the inheritance is expressed),
  // not the base class's own definition.
  SourceLocation Loc = Base.getBaseTypeLoc();
  Diags.Report(Loc, diag::note_type_ownership_derives_from_base_inferred)
      << asDecl() << spellOutcome(asDecl(), Outcome) << asString(Outcome)
      << SourceRange(Loc);
}

// holds field % of type % that {was inferred as %|was annotated as %|
// could not be inferred|was annotated as 'self-contained' if its template
// arguments are}
void HoldsField::report(DiagnosticsEngine &Diags) const {
  SourceLocation Loc = Field->getLocation();
  Diags.Report(Loc, diag::note_type_ownership_holds_field_inferred)
      << fieldDisplayName(Field) << CheckedRecord
      << spellOutcome(CheckedRecord, Outcome) << asString(Outcome)
      << SourceRange(Loc);
}

// holds pointer field % to type % that {was inferred as %|was annotated as %|
// could not be inferred|was annotated as 'self-contained' if its template
// arguments are}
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
// annotated as %|could not be inferred|was annotated as 'self-contained' if its
// template arguments are}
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
/// Identifies a use of a record: through a base, a field (holding it or
/// pointing to it), or a template argument.
using UseKey = std::variant<const CXXBaseSpecifier *, const FieldDecl *,
                            std::pair<const TemplateTypeParmDecl *, QualType>>;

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

  /// Identifies the use that a context note describes, so that it's emitted
  /// only once even if several of its template arguments are blamed.
  std::optional<UseKey> ContextKey;

private:
  std::variant<HoldsReferenceField, HoldsUnmanagedRawPtrField, DerivesFrom,
               HoldsField, PointsTo, PointsToOpaque, DecomposedTemplateArgument,
               NotInstantiatedDestructor, OpaqueUserDeclaredDestructor>
      Data;
};
} // namespace

static void emitNotes(DiagnosticsEngine &Diags, ArrayRef<Note> Reasons) {
  llvm::DenseSet<UseKey> EmittedContexts;
  for (const Note &R : Reasons) {
    if (!R.ContextKey || EmittedContexts.insert(*R.ContextKey).second)
      R.emitNotes(Diags);
  }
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

/// The reference counterpart of Type::isObjectPointerType().
static bool isObjectReferenceType(QualType Ty) {
  return Ty->isReferenceType() && !Ty->isFunctionReferenceType();
}

/// Look through every level of pointers and of element or value types.
/// E.g. for `T *const (*)[4]` this yields `T`.
static QualType getTransitivePointeeType(QualType Ty) {
  while (true) {
    QualType T = getTransitiveElementOrValueType(Ty);
    if (!T->isObjectPointerType())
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

  using ViaKind =
      std::variant<ViaBase, ViaField, ViaPointee, ViaTemplateArgument>;

  Edge(ViaKind Via, const RecordDecl *Used)
      : Via(Via), DependsOn(Used), UsedRecord(Used) {}

  ViaKind Via;
  const RecordDecl *DependsOn; ///< The definition we depend on.
  /// The record that the use refers to, which the note describes.
  /// A use of a conditionally annotated specialization depends on its template
  /// arguments instead.
  const RecordDecl *UsedRecord;
  /// The trusted use of a conditionally annotated specialization that this
  /// template argument is blamed in, if any.
  std::optional<Note> Context;

  /// The note describing this edge as the context of its template arguments.
  Note makeContextNote() const {
    // The conditional spelling doesn't show the outcome.
    Note N = makeNote(Result::SelfContained);
    N.ContextKey = std::visit(
        llvm::makeVisitor([&](ViaBase B) -> UseKey { return B.Spec; },
                          [&](ViaField F) -> UseKey { return F.Field; },
                          [&](ViaPointee P) -> UseKey { return P.Field; },
                          [&](ViaTemplateArgument A) -> UseKey {
                            return std::pair{A.Param, A.Arg};
                          }),
        Via);
    return N;
  }

  /// The notes explaining \p Outcome: the context first, if any.
  SmallVector<Note> makeNotes(Result Outcome) const {
    SmallVector<Note> Notes;
    if (Context)
      Notes.push_back(*Context);
    Notes.push_back(makeNote(Outcome));
    return Notes;
  }

  Note makeNote(Result Outcome) const {
    return std::visit(
        llvm::makeVisitor(
            [&](ViaBase B) -> Note { return DerivesFrom{*B.Spec, Outcome}; },
            [&](ViaField F) -> Note {
              return HoldsField{F.Field, UsedRecord, Outcome};
            },
            [&](ViaPointee P) -> Note {
              return PointsTo{P.Field, UsedRecord, Outcome};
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
                                   SelfContainedIfReporter &Reporter);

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
                  const DenseMap<const RecordDecl *, State> &Finished,
                  SelfContainedIfReporter &Reporter)
      : Finished{Finished}, Reporter{Reporter}, Root{getOrCreate(Root)} {}

  RecordNode *getRoot() const { return Root; }

  ArrayRef<RecordNode *> getDeps(RecordNode *N) {
    if (!N->Deps) {
      SmallVector<RecordNode *> Deps;
      for (const Item &I : N->Items) {
        const auto *E = std::get_if<Edge>(&I);
        if (E && !Finished.contains(E->DependsOn)) {
          Deps.push_back(getOrCreate(E->DependsOn));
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
          RecordNode{*this, Def, decompose(Def, Reporter), std::nullopt};
    }
    return It->second;
  }

  const DenseMap<const RecordDecl *, State> &Finished;
  SelfContainedIfReporter &Reporter;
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
class SelfContainmentAnalysis final : public DynamicRecursiveASTVisitor {
public:
  explicit SelfContainmentAnalysis(DiagnosticsEngine &Diags) : Diags(Diags) {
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

  /// The annotation that the inference of \p Def is checked against.
  /// The conditional annotation only claims self-containment when the
  /// template arguments it names are self-contained, and makes no claim
  /// otherwise.
  std::optional<Result> getCheckedAnnotation(const RecordDecl *Def);

  DiagnosticsEngine &Diags;

  /// The final inference result of each record definition we have seen.
  DenseMap<const RecordDecl *, State> Cache;

  SelfContainedIfReporter Reporter{Diags};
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

  std::optional<Result> Annotation = getCheckedAnnotation(R);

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

static void addTemplateArgument(SmallVectorImpl<Item> &Items, QualType Arg,
                                Edge Use, SelfContainedIfReporter &Reporter);

/// Add the contribution of a use of \p RD, explained by \p Use, if \p RD has a
/// conditional annotation to trust.
/// Then it's as self-contained as the template arguments it names, regardless
/// of its own bases and fields, which are checked where it's defined.
/// \p RD may be an uninstantiated specialization.
/// Returns false if there's nothing to trust.
static bool addTrustedSelfContainedIf(SmallVectorImpl<Item> &Items,
                                      const RecordDecl *RD, Edge Use,
                                      SelfContainedIfReporter &Reporter) {
  SmallVector<StringRef> Names = conditionalSelfContainedParams(RD);
  std::optional<SelfContainedIfArgs> Args =
      resolveSelfContainedIfArgs(RD, Names, &Reporter);
  if (!Args)
    return false;

  Items.emplace_back(State{Result::SelfContained, {}});
  // Blame each argument in the context of the outermost trusted use.
  Note Context = Use.Context ? *Use.Context : Use.makeContextNote();
  for (const auto &[Param, Arg] : *Args) {
    Edge ArgUse{Edge::ViaTemplateArgument{Param, Arg}, /*Used=*/nullptr};
    ArgUse.Context = Context;
    addTemplateArgument(Items, Arg, ArgUse, Reporter);
  }
  return true;
}

/// Add the dependency \p E on a use of its target.
/// Uses take the annotation of the target as a constant if there is one.
/// Definitions are always inferred, to check against their annotation.
static void addEdge(SmallVectorImpl<Item> &Items, Edge E,
                    SelfContainedIfReporter &Reporter) {
  assert(E.DependsOn->isThisDeclarationADefinition());

  // If the target is annotated, trust that for the current use.
  if (std::optional<Result> Trusted = getOwnershipAnnotation(E.DependsOn)) {
    Items.emplace_back(State{*Trusted, E.makeNotes(*Trusted)});
    return;
  }

  if (addTrustedSelfContainedIf(Items, E.DependsOn, E, Reporter))
    return;
  Items.emplace_back(std::move(E));
}

/// Add the contribution of what the raw-pointer field \p F points to.
static void addPointee(SmallVectorImpl<Item> &Items, const FieldDecl *F,
                       SelfContainedIfReporter &Reporter) {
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
    addEdge(Items, Edge{Edge::ViaPointee{F}, Def}, Reporter);
    return;
  }

  // We can't look into the pointee, but we can still trust its annotation.
  const RecordDecl *Latest = RD->getMostRecentDecl();
  if (std::optional<Result> Trusted = getOwnershipAnnotation(Latest)) {
    Items.emplace_back(State{*Trusted, {PointsTo{F, Latest, *Trusted}}});
    return;
  }
  if (addTrustedSelfContainedIf(Items, Latest,
                                Edge{Edge::ViaPointee{F}, Latest}, Reporter))
    return;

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
                SmallVectorImpl<const FieldDecl *> &RawPointerFields,
                SelfContainedIfReporter &Reporter) {
  for (const auto *F : Def->fields()) {
    // The members of anonymous records are managed by this record.
    if (F->isAnonymousStructOrUnion()) {
      const RecordDecl *Anon = F->getType()->getAsRecordDecl()->getDefinition();
      decomposeFields(Anon, Items, RawPointerFields, Reporter);
      continue;
    }

    QualType Ty = getTransitiveElementOrValueType(F->getType());

    // Reference fields are not self-contained.
    if (isObjectReferenceType(Ty)) {
      Items.emplace_back(State{Result::View, {HoldsReferenceField{F}}});
      continue;
    }

    // Pointer fields might or might not be self-contained.
    // It depends on whether they are properly managed, so check them later.
    if (Ty->isObjectPointerType()) {
      RawPointerFields.push_back(F);
      continue;
    }

    // Handle record fields.
    if (const auto *FieldRec = Ty->getAsRecordDecl())
      addEdge(Items, Edge{Edge::ViaField{F}, FieldRec->getDefinition()},
              Reporter);
  }
}

static bool hasDefaultedDestructor(const CXXDestructorDecl *Dtor) {
  const auto *Def = cast_or_null<CXXDestructorDecl>(Dtor->getDefinition());
  return Def && Def->isDefaulted();
}

/// Check each raw-pointer field and decide if any of them are left unmanaged
/// by the destructor.
static State
handleRawPointerFields(const RecordDecl *Def,
                       ArrayRef<const FieldDecl *> RawPointerFields) {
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
  // TODO: Implement this using LifetimeSafetyAnalysis and ownership_takes.
  if (Dtor->getBody()) {
    // For now, just return Unknown as this is not implemented.
    return WithUnmanagedFields(Result::Unknown);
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

/// Add the contribution of the template argument \p Arg, explained by \p Use.
/// A reference or raw pointer is a view, a record is inferred, and anything
/// else is trivially self-contained.
static void addTemplateArgument(SmallVectorImpl<Item> &Items, QualType Arg,
                                Edge Use, SelfContainedIfReporter &Reporter) {
  QualType Ty = getTransitiveElementOrValueType(Arg);
  auto Constant = [&](Result Outcome) {
    Items.emplace_back(State{Outcome, Use.makeNotes(Outcome)});
  };

  if (isObjectReferenceType(Ty) || Ty->isObjectPointerType())
    return Constant(Result::View);

  const RecordDecl *RD = Ty->getAsRecordDecl();
  if (!RD)
    return Constant(Result::TriviallySelfContained);

  // The argument may be incomplete, unlike a base or a field.
  if (const RecordDecl *ArgDef = RD->getDefinition()) {
    Use.DependsOn = ArgDef;
    return addEdge(Items, Use, Reporter);
  }
  const RecordDecl *Latest = RD->getMostRecentDecl();
  if (std::optional<Result> Trusted = getOwnershipAnnotation(Latest))
    return Constant(*Trusted);
  if (!addTrustedSelfContainedIf(Items, Latest, Use, Reporter))
    Constant(Result::Unknown);
}

/// Decompose the conditional annotation of \p Def into its template arguments.
static void
decomposeConditionalSelfContainedParams(const RecordDecl *Def,
                                        SmallVectorImpl<Item> &Items,
                                        SelfContainedIfReporter &Reporter) {
  SmallVector<StringRef> Names = conditionalSelfContainedParams(Def);
  std::optional<SelfContainedIfArgs> Args =
      resolveSelfContainedIfArgs(Def, Names, &Reporter);
  if (!Args)
    return;
  for (const auto &[Param, Arg] : *Args) {
    Edge Use{Edge::ViaTemplateArgument{Param, Arg}, /*Used=*/nullptr};
    addTemplateArgument(Items, Arg, Use, Reporter);
  }
}

/// Decompose the definition \p Def into its contributions, in the order of
/// bases, fields, the raw-pointer verdict, the pointees, then the template
/// arguments named by the conditional annotation.
/// This doesn't infer other records.
static SmallVector<Item> decompose(const RecordDecl *Def,
                                   SelfContainedIfReporter &Reporter) {
  assert(Def->isThisDeclarationADefinition());
  SmallVector<Item> Items;

  // Decompose into the base classes.
  if (const auto *Class = dyn_cast<CXXRecordDecl>(Def)) {
    for (const CXXBaseSpecifier &BaseSpec : Class->bases()) {
      const CXXRecordDecl *Base =
          BaseSpec.getType()->getAsCXXRecordDecl()->getDefinition();
      addEdge(Items, Edge{Edge::ViaBase{&BaseSpec}, Base}, Reporter);
    }
  }

  // We only want to mark a class trivially self-contained if it has no fields.
  if (!Def->field_empty())
    Items.emplace_back(State{Result::SelfContained, {}});

  // Decompose into the fields.
  SmallVector<const FieldDecl *> RawPointerFields;
  decomposeFields(Def, Items, RawPointerFields, Reporter);

  // Check each raw-pointer field if they are managed by the destructor.
  Items.emplace_back(handleRawPointerFields(Def, RawPointerFields));

  // Either way, our outcome is at least as bad as the pointees'.
  for (const FieldDecl *F : RawPointerFields)
    addPointee(Items, F, Reporter);

  decomposeConditionalSelfContainedParams(Def, Items, Reporter);

  return Items;
}

State SelfContainmentAnalysis::resolve(Item &I) const {
  if (auto *S = std::get_if<State>(&I))
    return std::move(*S);
  const Edge &E = std::get<Edge>(I);
  Result Outcome = Cache.at(E.DependsOn).Outcome;
  // Self-contained outcomes keep no notes, so don't make any.
  if (Outcome < Result::Unknown)
    return State{Outcome, {}};
  return State{Outcome, E.makeNotes(Outcome)};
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
      if (!E || E->DependsOn != N->Def)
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
    return E && IndexOf.contains(E->DependsOn);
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
      Dependents[IndexOf.at(std::get<Edge>(I).DependsOn)].push_back(Index);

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
        if (DistanceToCause[IndexOf.at(E.DependsOn)] + 1 ==
            DistanceToCause[Index])
          Final.join(State{SCCOutcome, E.makeNotes(SCCOutcome)});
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

  DependencyGraph Graph{Def, Cache, Reporter};

  // The components come in post-order, so every dependency outside of a
  // component is finished by the time we get to it.
  for (auto SCC : make_range(llvm::scc_begin(&Graph), llvm::scc_end(&Graph)))
    finalizeSCC(SCC);

  return Cache.at(Def);
}

std::optional<Result>
SelfContainmentAnalysis::getCheckedAnnotation(const RecordDecl *Def) {
  if (std::optional<Result> Annotation = getOwnershipAnnotation(Def))
    return Annotation;

  SmallVector<StringRef> Names = conditionalSelfContainedParams(Def);
  std::optional<SelfContainedIfArgs> Args =
      resolveSelfContainedIfArgs(Def, Names, &Reporter);
  if (!Args)
    return std::nullopt;

  // Evaluate the condition the same way a use of Def would.
  SmallVector<Item> Items;
  for (const auto &[Param, Arg] : *Args) {
    Edge Use{Edge::ViaTemplateArgument{Param, Arg}, /*Used=*/nullptr};
    addTemplateArgument(Items, Arg, Use, Reporter);
  }
  Result Condition = Result::TriviallySelfContained;
  for (Item &I : Items) {
    if (const auto *E = std::get_if<Edge>(&I))
      inferDefinition(E->DependsOn);
    Condition = join(Condition, resolve(I).Outcome);
  }

  if (Condition >= Result::Unknown)
    return std::nullopt;
  return Result::SelfContained;
}

void ownership::inferClassSelfContainment(ASTContext &Ctx) {
  SelfContainmentAnalysis{Ctx.getDiagnostics()}.TraverseAST(Ctx);
}

bool ownership::shouldRunSelfContainmentInference(
    const DiagnosticsEngine &Diags) {
  constexpr unsigned DiagIDs[] = {
      diag::warn_type_ownership_suggest_trivially_self_contained,
      diag::warn_type_ownership_suggest_self_contained,
      diag::warn_type_ownership_suggest_view,
      diag::warn_type_ownership_could_not_infer_self_containment,
      diag::warn_type_ownership_annotation_mismatch,
      diag::warn_type_ownership_escapable_if_not_template,
      diag::warn_type_ownership_escapable_if_empty,
      diag::warn_type_ownership_escapable_if_unknown_param};
  // Don't enable this via -Weverything - see rdar://190623069.
  for (unsigned DiagID : DiagIDs)
    if (IsDiagEnabledExcludingWeverything(Diags, DiagID, SourceLocation()))
      return true;
  return false;
}
