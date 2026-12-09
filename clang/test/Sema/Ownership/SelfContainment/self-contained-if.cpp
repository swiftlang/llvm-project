// RUN: %clang_cc1 -fsyntax-only -I %S/Inputs -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// SWIFT_SELF_CONTAINED_IF(T, ...) decomposes a specialization into the named template
// arguments, in addition to its bases and fields.

#include "RealOwnershipAnnotations.h"

// A scalar element leaves the verdict to the fields.
// expected-warning@+2 {{type 'VectorScalar<int>' was inferred as 'self-contained'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorScalar {
  unsigned size;
};
VectorScalar<int> v_scalar;

// A container of raw pointers is a view.
// That doesn't contradict SWIFT_SELF_CONTAINED_IF, so it's no annotation mismatch.
// expected-note@+1 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorPtr {
  // expected-warning@-1 {{type 'VectorPtr<int *>' was inferred as 'view'}}
  unsigned size;
};
VectorPtr<int *> v_ptr;

// A container of references is a view.
// expected-note@+1 {{decomposed into template argument 'T' of type 'int &' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorRef {
  // expected-warning@-1 {{type 'VectorRef<int &>' was inferred as 'view'}}
  unsigned size;
};
VectorRef<int &> v_ref;

// The fields still count.
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorOpaque {
  // expected-warning@-1 {{could not infer the self-containment of type 'VectorOpaque<int>'}}
  void *storage; // expected-note {{holds unmanaged raw-pointer field 'storage'}}
  // expected-note@-1 {{holds pointer field 'storage' to opaque type 'void'}}
  ~VectorOpaque(); // expected-note {{declares a destructor whose body is not visible}}
};
VectorOpaque<int> v_opaque;

// A view element is worse than unknown fields, so only the element is blamed.
// expected-note@+1 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorOpaquePtr {
  // expected-warning@-1 {{type 'VectorOpaquePtr<int *>' was inferred as 'view'}}
  void *storage;
  ~VectorOpaquePtr();
};
VectorOpaquePtr<int *> v_opaque_ptr;

// Both the fields and the element are blamed.
// expected-note@+1 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) SpanPtr {
  // expected-warning@-1 {{type 'SpanPtr<int *>' was inferred as 'view'}}
  char *begin; // expected-note {{holds unmanaged raw-pointer field 'begin'}}
};
SpanPtr<int *> s_ptr;

// A record element is inferred.
// expected-warning@+1 {{type 'SomeView' was inferred as 'view'}}
struct SomeView {
  int *p; // expected-note {{holds unmanaged raw-pointer field 'p'}}
};

// expected-note@+1 {{decomposed into template argument 'T' of type 'SomeView' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) VectorView {
  // expected-warning@-1 {{type 'VectorView<SomeView>' was inferred as 'view'}}
  unsigned size;
};
VectorView<SomeView> v_view;

// Fields and bases that use the element count too, even if the element is blamed as well.
// expected-note@+1 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) ByValue {
  // expected-warning@-1 {{type 'ByValue<int *>' was inferred as 'view'}}
  T val; // expected-note {{holds unmanaged raw-pointer field 'val'}}
};
ByValue<int *> by_value;

// expected-note@+1 {{decomposed into template argument 'T' of type 'SomeView' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) DerivedFrom : T {};
// expected-note@-1 {{derives from class 'SomeView' that was inferred as 'view'}}
// expected-warning@-2 {{type 'DerivedFrom<SomeView>' was inferred as 'view'}}
DerivedFrom<SomeView> derived_from;

// Only the worst argument is blamed.
// expected-note@+1 {{decomposed into template argument 'Val' of type 'int *' that was inferred as 'view'}}
template <class Key, class Val>
struct SWIFT_SELF_CONTAINED_IF(Key, Val) Map {
  // expected-warning@-1 {{type 'Map<int, int *>' was inferred as 'view'}}
  unsigned size;
};
Map<int, int *> m;

// An incomplete element can't be inferred, but its annotation is trusted.
struct Incomplete;
struct SWIFT_VIEW IncompleteView;

// expected-note@+2 {{decomposed into template argument 'T' of type 'Incomplete' that could not be inferred}}
// expected-note@+1 {{decomposed into template argument 'T' of type 'IncompleteView' that was annotated as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) Box {
  // expected-warning@-1 {{could not infer the self-containment of type 'Box<Incomplete>'}}
  // expected-warning@-2 {{type 'Box<IncompleteView>' was inferred as 'view'}}
  unsigned size;
};
Box<Incomplete> b_incomplete;
Box<IncompleteView> b_incomplete_view;

// An empty container stays trivial.
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) Empty {};
// expected-warning@-1 {{type 'Empty<int>' was inferred as 'trivially-self-contained'}}
Empty<int> e;

// A partial specialization names its own parameters.
template <class U, int N>
struct Buffer;

// expected-note@+1 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) Buffer<T, 0> {
  // expected-warning@-1 {{type 'Buffer<int *, 0>' was inferred as 'view'}}
  unsigned size;
};
Buffer<int *, 0> b;

// Explicit instantiations inherit SWIFT_SELF_CONTAINED_IF.
template <class T> // expected-note {{decomposed into template argument 'T' of type 'char *' that was inferred as 'view'}}
struct SWIFT_SELF_CONTAINED_IF(T) ExplicitBox {
  unsigned size;
};
// expected-warning@+1 {{type 'ExplicitBox<int>' was inferred as 'self-contained'}}
extern template struct ExplicitBox<int>;
// expected-warning@+1 {{type 'ExplicitBox<char *>' was inferred as 'view'}}
template struct ExplicitBox<char *>;
