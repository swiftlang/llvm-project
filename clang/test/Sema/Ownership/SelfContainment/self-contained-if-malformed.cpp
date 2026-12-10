// RUN: %clang_cc1 -fsyntax-only -I %S/Inputs -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// A malformed SWIFT_SELF_CONTAINED_IF is diagnosed once, where it's written,
// when the inference first reaches a record that carries it.
// It is otherwise ignored.

#include "RealOwnershipAnnotations.h"

// expected-warning@+2 {{conditional self-containment may only be declared on a class template}}
// expected-warning@+1 {{type 'NotATemplate' was inferred as 'trivially-self-contained'}}
struct SWIFT_SELF_CONTAINED_IF(T) NotATemplate {};

// Reported once, not for every specialization.
// expected-warning@+3 {{type 'BadName<long *>' was inferred as 'self-contained'}}
// expected-warning@+2 {{type 'BadName<char *>' was inferred as 'self-contained'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(Nope) BadName { // expected-warning {{'Nope' does not name a template parameter of this template}}
  unsigned size;
};
BadName<long *> bad_name_1;
BadName<char *> bad_name_2;

// Uses of a malformed annotation don't trust it, and don't report it again.
struct SWIFT_SELF_CONTAINED_IF(T) NotATemplateView {
  // expected-warning@-1 {{conditional self-containment may only be declared on a class template}}
  // expected-warning@-2 {{type 'NotATemplateView' was inferred as 'view'}}
  int *raw; // expected-note {{holds unmanaged raw-pointer field 'raw'}}
};
struct HoldsNotATemplateView {
  // expected-warning@-1 {{type 'HoldsNotATemplateView' was inferred as 'view'}}
  NotATemplateView v; // expected-note {{holds field 'v' of type 'NotATemplateView' that was inferred as 'view'}}
};

template <class T>
struct SWIFT_SELF_CONTAINED_IF(Nope) BadNameView {
  // expected-warning@-1 {{'Nope' does not name a template parameter of this template}}
  // expected-warning@-2 {{type 'BadNameView<int>' was inferred as 'view'}}
  int *raw; // expected-note {{holds unmanaged raw-pointer field 'raw'}}
};
struct HoldsBadNameView {
  // expected-warning@-1 {{type 'HoldsBadNameView' was inferred as 'view'}}
  BadNameView<int> v; // expected-note {{holds field 'v' of type 'BadNameView<int>' that was inferred as 'view'}}
};

// A non-type parameter can't be named either.
// expected-warning@+2 {{type 'NonType<0>' was inferred as 'self-contained'}}
template <int N>
struct SWIFT_SELF_CONTAINED_IF(N) NonType { // expected-warning {{'N' is not a type template parameter}}
  unsigned size;
};
NonType<0> non_type;

// Neither can a template template parameter.
template <class> struct Inner {};
// expected-warning@+2 {{type 'TemplateTemplate<Inner>' was inferred as 'self-contained'}}
template <template <class> class TT>
struct SWIFT_SELF_CONTAINED_IF(TT) TemplateTemplate { // expected-warning {{'TT' is not a type template parameter}}
  unsigned size;
};
TemplateTemplate<Inner> template_template;

// An empty list names nothing, so it's ignored, as in Swift.
// expected-warning@+2 {{type 'EmptyList<int>' was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF() EmptyList { // expected-warning {{empty conditional self-containment is ignored}}
  int *raw; // expected-note {{holds unmanaged raw-pointer field 'raw'}}
};
EmptyList<int> empty_list;

// A member class of a class template is not a template itself.
template <class T>
struct Outer { // expected-warning {{type 'Outer<int>' was inferred as 'trivially-self-contained'}}
  // expected-warning@+2 {{conditional self-containment may only be declared on a class template}}
  // expected-warning@+1 {{type 'Outer<int>::Inner' was inferred as 'self-contained'}}
  struct SWIFT_SELF_CONTAINED_IF(T) Inner {
    unsigned size;
  };
};
Outer<int>::Inner inner;

// Limitation: A partial specialization can only name its own parameters,
// not the ones of the primary template.
template <class U, int N>
struct Buffer;

// expected-warning@+2 {{type 'Buffer<int *, 0>' was inferred as 'self-contained'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(U) Buffer<T, 0> { // expected-warning {{'U' does not name a template parameter of this template}}
  unsigned size;
};
Buffer<int *, 0> buffer;

// Limitation: a template that is never instantiated is never inferred, so its
// SWIFT_SELF_CONTAINED_IF is not diagnosed.
template <class T>
struct SWIFT_SELF_CONTAINED_IF(Nope) NeverInstantiated {
  unsigned size;
};

// A pointer to it doesn't instantiate it, so it's still not diagnosed.
struct PointsToNeverInstantiated {
  // expected-warning@-1 {{could not infer the self-containment of type 'PointsToNeverInstantiated'}}
  NeverInstantiated<int> *p; // expected-note {{holds unmanaged raw-pointer field 'p'}}
  // expected-note@-1 {{holds pointer field 'p' to type 'NeverInstantiated<int>' that is not instantiated in this translation unit}}
  ~PointsToNeverInstantiated(); // expected-note {{declares a destructor whose body is not visible}}
};
