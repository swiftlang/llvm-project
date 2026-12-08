// RUN: %clang_cc1 -fsyntax-only -I %S/Inputs -Wtype-ownership -Wtype-ownership-suggestions %s -verify

#include "RealOwnershipAnnotations.h"
#include "RealOwnershipTakesAnnotations.h"

// Raw-pointer fields are decomposed into their pointees: a record is at least
// as bad as anything it points to. Records that point to each other form
// cycles, which are inferred as a whole (coinductively): a cycle alone never
// makes a record less self-contained.

// A self-reference adds nothing to its own outcome, nor a note.
struct Node { // expected-warning {{could not infer the self-containment of type 'Node'}}
  Node *next; // expected-note {{holds unmanaged raw-pointer field 'next'}}
  ~Node();    // expected-note {{declares a destructor whose body is not visible}}
};

// Mutually recursive records share their outcome. Only the record whose own
// reasons don't explain the outcome points at the other.
struct Pong;
struct Ping { // expected-warning {{type 'Ping' was inferred as 'view'}}
  const int &r; // expected-note {{holds reference field 'r'}}
  Pong *pong;
  ~Ping();
};
struct Pong { // expected-warning {{type 'Pong' was inferred as 'view'}}
  Ping *ping; // expected-note {{holds pointer field 'ping' to type 'Ping' that was inferred as 'view'}}
  ~Pong();
};

// A member of a cycle that isn't to blame for the outcome only points at the
// members that are closest to the cause, not at all of them.
struct Mid;
struct Culprit;
struct Far { // expected-warning {{type 'Far' was inferred as 'view'}}
  Mid *mid;
  Culprit *culprit; // expected-note {{holds pointer field 'culprit' to type 'Culprit' that was inferred as 'view'}}
  ~Far();
};
struct Mid { // expected-warning {{type 'Mid' was inferred as 'view'}}
  Far *far;
  Culprit *culprit; // expected-note {{holds pointer field 'culprit' to type 'Culprit' that was inferred as 'view'}}
  ~Mid();
};
struct Culprit { // expected-warning {{type 'Culprit' was inferred as 'view'}}
  const int &r; // expected-note {{holds reference field 'r'}}
  Far *far; // expected-note {{holds unmanaged raw-pointer field 'far'}}
  Mid *mid; // expected-note {{holds unmanaged raw-pointer field 'mid'}}
};

// The cause can be further away, but it is still explained along a shortest
// path.
struct Hop2;
struct Hop3;
struct Hop1 { // expected-warning {{type 'Hop1' was inferred as 'view'}}
  Hop2 *next; // expected-note {{holds pointer field 'next' to type 'Hop2' that was inferred as 'view'}}
  ~Hop1();
};
struct Hop2 { // expected-warning {{type 'Hop2' was inferred as 'view'}}
  Hop3 *next; // expected-note {{holds pointer field 'next' to type 'Hop3' that was inferred as 'view'}}
  ~Hop2();
};
struct Hop3 { // expected-warning {{type 'Hop3' was inferred as 'view'}}
  const int &r; // expected-note {{holds reference field 'r'}}
  Hop1 *next; // expected-note {{holds unmanaged raw-pointer field 'next'}}
};

// A cycle through a base class. 'Derived' has no fields of its own, but it is
// not trivially self-contained, as its base has a field.
struct Derived;
struct Holder { // expected-warning {{could not infer the self-containment of type 'Holder'}}
  Derived *derived; // expected-note {{holds unmanaged raw-pointer field 'derived'}}
  ~Holder(); // expected-note {{declares a destructor whose body is not visible}}
};
// expected-note@+1 {{derives from class 'Holder' that could not be inferred}}
struct Derived : Holder {}; // expected-warning {{could not infer the self-containment of type 'Derived'}}

// A cycle through a smart pointer held by value.
template <typename T>
struct UniquePtr { // expected-warning {{could not infer the self-containment of type 'UniquePtr<Tree>'}}
  T *p; // expected-note {{holds unmanaged raw-pointer field 'p'}}
  ~UniquePtr() { delete p; } // expected-note {{destructor was not instantiated for this specialization}}
};
struct Tree { // expected-warning {{could not infer the self-containment of type 'Tree'}}
  UniquePtr<Tree> left; // expected-note {{holds field 'left' of type 'UniquePtr<Tree>' that could not be inferred}}
  int value;
};

// Nothing is known about an incomplete pointee.
struct Impl;
struct Pimpl {  // expected-warning {{could not infer the self-containment of type 'Pimpl'}}
  Impl *impl;   // expected-note {{holds unmanaged raw-pointer field 'impl'}}
                // expected-note@-1 {{holds pointer field 'impl' to incomplete type 'Impl'}}
  ~Pimpl();     // expected-note {{declares a destructor whose body is not visible}}
};

// Not even if the destructor visibly releases it.
void releaseImpl(Impl *) OWNERSHIP_TAKES(1);
struct ReleasesImpl { // expected-warning {{could not infer the self-containment of type 'ReleasesImpl'}}
  Impl *impl;         // expected-note {{holds unmanaged raw-pointer field 'impl'}}
                      // expected-note@-1 {{holds pointer field 'impl' to incomplete type 'Impl'}}
  ~ReleasesImpl() { releaseImpl(impl); }
};

// Nor about a type-erased one.
struct Erased { // expected-warning {{could not infer the self-containment of type 'Erased'}}
  void *data;   // expected-note {{holds unmanaged raw-pointer field 'data'}}
                // expected-note@-1 {{holds pointer field 'data' to opaque type 'void'}}
  ~Erased();    // expected-note {{declares a destructor whose body is not visible}}
};

// Nor about a specialization that was never instantiated.
template <typename T> struct Box { T value; };
struct HoldsBox { // expected-warning {{could not infer the self-containment of type 'HoldsBox'}}
  Box<int> *box;  // expected-note {{holds unmanaged raw-pointer field 'box'}}
                  // expected-note@-1 {{holds pointer field 'box' to type 'Box<int>' that is not instantiated in this translation unit}}
  ~HoldsBox();    // expected-note {{declares a destructor whose body is not visible}}
};

// The annotation of the template is trusted even without an instantiation.
template <typename T> struct SWIFT_VIEW ViewBox { T value; };
struct HoldsViewBox { // expected-warning {{type 'HoldsViewBox' was inferred as 'view'}}
  ViewBox<int> *box;  // expected-note {{holds pointer field 'box' to type 'ViewBox<int>' that was annotated as 'view'}}
  ~HoldsViewBox();
};

// An explicit specialization that is declared but not defined can't be
// instantiated, so it is just incomplete.
template <> struct Box<char>;
struct HoldsExplicitBox { // expected-warning {{could not infer the self-containment of type 'HoldsExplicitBox'}}
  Box<char> *box;         // expected-note {{holds unmanaged raw-pointer field 'box'}}
                          // expected-note@-1 {{holds pointer field 'box' to incomplete type 'Box<char>'}}
  ~HoldsExplicitBox();    // expected-note {{declares a destructor whose body is not visible}}
};

// So is a specialization of a template that is only forward-declared.
template <typename T> struct Fwd;
struct HoldsFwd { // expected-warning {{could not infer the self-containment of type 'HoldsFwd'}}
  Fwd<int> *fwd;  // expected-note {{holds unmanaged raw-pointer field 'fwd'}}
                  // expected-note@-1 {{holds pointer field 'fwd' to incomplete type 'Fwd<int>'}}
  ~HoldsFwd();    // expected-note {{declares a destructor whose body is not visible}}
};

// Function pointees don't refer to an object, so they contribute nothing.
struct Callbacks {        // expected-warning {{could not infer the self-containment of type 'Callbacks'}}
  void (**handlers)(int); // expected-note {{holds unmanaged raw-pointer field 'handlers'}}
  ~Callbacks();           // expected-note {{declares a destructor whose body is not visible}}
};

// Every level of indirection is looked through.
struct HasRef {   // expected-warning {{type 'HasRef' was inferred as 'view'}}
  const int &r;   // expected-note {{holds reference field 'r'}}
};
struct Children {               // expected-warning {{type 'Children' was inferred as 'view'}}
  HasRef *const (*children)[4]; // expected-note {{holds pointer field 'children' to type 'HasRef' that was inferred as 'view'}}
  ~Children();
};

// An annotation is trusted without looking into the record, which breaks the
// cycle: 'Owner' only depends on the annotation of 'AnnotatedNode'.
struct Owner;
struct SWIFT_SELF_CONTAINED AnnotatedNode { // expected-warning {{could not infer the self-containment of type 'AnnotatedNode'}}
  Owner *owner; // expected-note {{holds unmanaged raw-pointer field 'owner'}}
                // expected-note@-1 {{holds pointer field 'owner' to type 'Owner' that could not be inferred}}
  ~AnnotatedNode(); // expected-note {{declares a destructor whose body is not visible}}
};
struct Owner {  // expected-warning {{could not infer the self-containment of type 'Owner'}}
  AnnotatedNode *node; // expected-note {{holds unmanaged raw-pointer field 'node'}}
  ~Owner();     // expected-note {{declares a destructor whose body is not visible}}
};

// Owning a view yields a view, whether or not the destructor manages the
// pointer.
template<typename T> void derefIfNotNull(T *p) { if (p) p->deref(); }

// expected-warning@+2 {{type 'String' was inferred as 'view'}}
// expected-note@+1 {{holds unmanaged raw-pointer field 'characters'}}
struct String { const char *characters; };

struct Parser { // expected-warning {{type 'Parser' was inferred as 'view'}}
  void deref() const { if (!--rc) delete this; }
  mutable unsigned rc{1};
  const String &s; // expected-note {{holds reference field 's'}}
};

template<typename T> struct Ref {
  ~Ref() { derefIfNotNull(m_ptr); }
  T *m_ptr; // expected-note {{holds pointer field 'm_ptr' to type 'Parser' that was inferred as 'view'}}
};

// expected-warning@+1 {{type 'Ref<Parser>' was inferred as 'view'}}
template struct Ref<Parser>;

// The same holds for an annotated pointee whose definition is never seen.
struct SWIFT_VIEW AnnotatedView;
void derefView(AnnotatedView *) OWNERSHIP_TAKES(1);

// expected-warning@+1 {{type 'OwnsAnnotatedView' was inferred as 'view'}}
struct OwnsAnnotatedView {
  ~OwnsAnnotatedView() { derefView(m_ptr); }
  AnnotatedView *m_ptr; // expected-note {{holds pointer field 'm_ptr' to type 'AnnotatedView' that was annotated as 'view'}}
};
