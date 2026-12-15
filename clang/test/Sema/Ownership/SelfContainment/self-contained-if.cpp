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
// expected-note@+1 3 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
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

// With self-contained arguments the annotation claims self-containment, so a
// failing field contradicts it.
// An argument that can't be inferred leaves the claim open.
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) BadField {
  // expected-warning@-1 {{type 'BadField<int>' was inferred as 'view'}}
  // expected-warning@-2 {{type 'BadField<int>' is annotated as 'self-contained' but was inferred as 'view'}}
  // expected-warning@-3 {{type 'BadField<Incomplete>' was inferred as 'view'}}
  int *raw; // expected-note 3 {{holds unmanaged raw-pointer field 'raw'}}
};
BadField<int> bad_field;
BadField<Incomplete> bad_field_incomplete;

// Uses trust the annotation, regardless of the bases and fields of the
// specialization.
template <class X, class Y> // expected-note 4 {{decomposed into template argument 'X' of type 'int *' that was inferred as 'view'}}
struct SWIFT_SELF_CONTAINED_IF(X) Pair {
  // expected-warning@-1 {{type 'Pair<int, int *>' was inferred as 'view'}}
  // expected-warning@-2 {{type 'Pair<int, int *>' is annotated as 'self-contained' but was inferred as 'view'}}
  // expected-warning@-3 {{type 'Pair<int *, int>' was inferred as 'view'}}
  X x; // expected-note {{holds unmanaged raw-pointer field 'x'}}
  Y y; // expected-note 2 {{holds unmanaged raw-pointer field 'y'}}
};

// expected-warning@+1 {{type 'HoldsPair' was inferred as 'self-contained'}}
struct SWIFT_SELF_CONTAINED HoldsPair {
  Pair<int, int *> p;
};

// expected-warning@+1 {{type 'DerivesFromPair' was inferred as 'self-contained'}}
struct DerivesFromPair : Pair<int, int *> {};

// The trusted annotation may contradict another one.
struct SWIFT_VIEW ViewOfPair {
  // expected-warning@-1 {{type 'ViewOfPair' was inferred as 'self-contained'}}
  // expected-warning@-2 {{type 'ViewOfPair' is annotated as 'view' but was inferred as 'self-contained'}}
  Pair<int, int *> p;
};

// When the arguments fail, so does the use.
struct HoldsFailingPair {
  // expected-warning@-1 {{type 'HoldsFailingPair' was inferred as 'view'}}
  Pair<int *, int> p; // expected-note {{holds field 'p' of type 'Pair<int *, int>' that was annotated as 'self-contained' if its template arguments are}}
};

struct DerivesFromFailingPair : Pair<int *, int> {};
// expected-note@-1 {{derives from class 'Pair<int *, int>' that was annotated as 'self-contained' if its template arguments are}}
// expected-warning@-2 {{type 'DerivesFromFailingPair' was inferred as 'view'}}

struct PointsToFailingPair {
  // expected-warning@-1 {{type 'PointsToFailingPair' was inferred as 'view'}}
  Pair<int *, int> *p; // expected-note {{holds unmanaged raw-pointer field 'p'}}
  // expected-note@-1 {{holds pointer field 'p' to type 'Pair<int *, int>' that was annotated as 'self-contained' if its template arguments are}}
};

// Uses of nested specializations are trusted all the way down.
template <class T> // expected-note {{decomposed into template argument 'T' of type 'VectorPtr<int *>' that was annotated as 'self-contained' if its template arguments are}}
struct SWIFT_SELF_CONTAINED_IF(T) Outer {
  // expected-warning@-1 {{type 'Outer<VectorPtr<int *>>' was inferred as 'view'}}
  unsigned size;
};
struct HoldsNested {
  // expected-warning@-1 {{type 'HoldsNested' was inferred as 'view'}}
  Outer<VectorPtr<int *>> v; // expected-note {{holds field 'v' of type 'Outer<VectorPtr<int *>>' that was annotated as 'self-contained' if its template arguments are}}
};

// A parameter pack stands for each of its elements; an empty one claims
// self-containment unconditionally.
template <class... Ts> // expected-note {{decomposed into template argument 'Ts' of type 'int *' that was inferred as 'view'}}
struct SWIFT_SELF_CONTAINED_IF(Ts) Tuple {
  // expected-warning@-1 {{type 'Tuple<int, int *>' was inferred as 'view'}}
  // expected-warning@-2 {{type 'Tuple<>' was inferred as 'self-contained'}}
  unsigned size;
};
Tuple<int, int *> tuple;
Tuple<> empty_tuple;

template <class... Ts>
struct SWIFT_SELF_CONTAINED_IF(Ts) RawTuple {
  // expected-warning@-1 {{type 'RawTuple<int>' was inferred as 'view'}}
  // expected-warning@-2 {{type 'RawTuple<int>' is annotated as 'self-contained' but was inferred as 'view'}}
  int *raw; // expected-note 2 {{holds unmanaged raw-pointer field 'raw'}}
};

// expected-warning@+1 {{type 'HoldsRawTuple' was inferred as 'self-contained'}}
struct HoldsRawTuple {
  RawTuple<int> t;
};

// An uninstantiated specialization is trusted too.
// expected-note@+1 2 {{decomposed into template argument 'T' of type 'int *' that was inferred as 'view'}}
template <class T>
struct SWIFT_SELF_CONTAINED_IF(T) Lazy {
  T val;
};

struct PointsToLazy {
  // expected-warning@-1 {{type 'PointsToLazy' was inferred as 'view'}}
  Lazy<int *> *p; // expected-note {{holds unmanaged raw-pointer field 'p'}}
  // expected-note@-1 {{holds pointer field 'p' to type 'Lazy<int *>' that was annotated as 'self-contained' if its template arguments are}}
};

template <class T> // expected-note {{decomposed into template argument 'T' of type 'Lazy<int *>' that was annotated as 'self-contained' if its template arguments are}}
struct SWIFT_SELF_CONTAINED_IF(T) Wrap {
  // expected-warning@-1 {{type 'Wrap<Lazy<int *>>' was inferred as 'view'}}
  // expected-warning@-2 {{type 'Wrap<Lazy<int>>' was inferred as 'self-contained'}}
  unsigned size;
};
Wrap<Lazy<int *>> wrap_lazy_view;
Wrap<Lazy<int>> wrap_lazy;

// Arguments blamed in the same use share its context.
template <class K, // expected-note 2 {{decomposed into template argument 'K' of type 'int *' that was inferred as 'view'}}
          class V> // expected-note 2 {{decomposed into template argument 'V' of type 'char *' that was inferred as 'view'}}
struct SWIFT_SELF_CONTAINED_IF(K, V) Dict {
  // expected-warning@-1 {{type 'Dict<int *, char *>' was inferred as 'view'}}
  unsigned size;
};
struct HoldsDict {
  // expected-warning@-1 {{type 'HoldsDict' was inferred as 'view'}}
  Dict<int *, char *> d;
  // expected-note@-1 {{holds field 'd' of type 'Dict<int *, char *>' that was annotated as 'self-contained' if its template arguments are}}
};
