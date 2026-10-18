// RUN: %clang_cc1 -fsyntax-only -Wlifetime-safety -Wno-dangling -verify %s

// A `[[clang::lifetimebound]]` reference-to-pointer parameter returned by value
// yields the pointer *value* read through the reference. The returned pointer
// therefore borrows whatever the reference referred to (the pointee), not the
// reference's own storage. This models WTF's
// `RawPtrTraits::exchange(StorageType& ptr [[clang::lifetimebound]], ...)`,
// which returns the old pointer that was stored in `ptr`.
//
// Before the indirection-depth alignment at the lifetimebound call site, the
// returned value was (incorrectly) tied to the reference's storage level, so
// the pointee's loan was dropped.

struct Obj {};
void use(Obj *);

// Exchange-shaped: returns the old value held in `slot`.
Obj *exchange_ptr(Obj *&slot [[clang::lifetimebound]], Obj *newVal);

// The returned pointer borrows the *pointee* (`local`), so returning it past
// `local`'s scope is a use-after-scope.
Obj *borrows_pointee() {
  Obj *saved;
  {
    Obj local;
    Obj *p = &local; // expected-warning {{stack memory associated with local variable 'local' is returned}}
    saved = exchange_ptr(p, nullptr); // expected-note {{result of call to 'exchange_ptr' aliases the storage of local variable 'local'}}
  }
  return saved; // expected-note {{returned here}}
}

// Reassigning the result from a non-dangling source is fine: no false positive.
Obj g;
Obj *no_false_positive() {
  Obj *p = &g;
  Obj *saved = exchange_ptr(p, nullptr); // borrows 'g' (static), ok
  return saved;                          // ok
}

// A by-value multi-level pointer parameter is NOT peeled: the returned `int**`
// is tied to the argument's top-level origin (the address it holds), exercising
// that the peel is gated to reference-to-pointer parameters only.
int **return_inner(int ***ppp [[clang::lifetimebound]]);
int **by_value_not_peeled() {
  int *p = nullptr;
  int **pp = &p;
  int ***ppp = &pp; // expected-warning {{stack memory associated with local variable 'pp' is returned}}
  return return_inner(ppp); // expected-note {{returned here}}
}

// A reference to a *multi-level* pointer must peel more than one level: the
// result's indirection depth is two shallower than the lvalue argument, so the
// loan must flow from the innermost pointee value (`local`), not from an
// intermediate pointer's storage. `deref_slot` returns `*slot`.
Obj *deref_slot(Obj **&slot [[clang::lifetimebound]]);

// Returned pointer borrows the pointee `local`; returning past its scope is a
// use-after-scope that names `local` (not the intermediate pointer `p`).
Obj *multi_level_borrows_pointee() {
  Obj *saved;
  {
    Obj local;
    Obj *p = &local; // expected-warning {{stack memory associated with local variable 'local' is returned}}
    Obj **pp = &p;
    saved = deref_slot(pp); // expected-note {{result of call to 'deref_slot' aliases the storage of local variable 'local'}}
  }
  return saved; // expected-note {{returned here}}
}

// No false positive: the intermediate pointer `p` dies at the end of the block,
// but the result aliases `g` (static), which outlives the use. Peeling only one
// level would wrongly blame `p` here.
Obj *multi_level_no_false_positive() {
  Obj *saved;
  {
    Obj *p = &g;
    Obj **pp = &p;
    saved = deref_slot(pp); // borrows 'g' (static), ok
  }
  use(saved); // ok
  return saved; // ok
}

