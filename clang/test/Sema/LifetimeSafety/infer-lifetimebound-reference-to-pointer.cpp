// RUN: %clang_cc1 -fsyntax-only -flifetime-safety-inference -fexperimental-lifetime-safety-tu-analysis -Wlifetime-safety -Wno-dangling -verify %s

// A reference-to-pointer parameter's placeholder loan is issued at the pointee
// (pointer-value) origin, so reads through the reference carry it. This lets
// TU-wide lifetime-safety inference observe the pointer escaping via the return
// of an exchange-shaped function and mark the parameter lifetimebound -- so an
// *unannotated* `T* exchange(T*& slot, ...)` (like WTF's RawPtrTraits::exchange
// forwarding to std::exchange) propagates the borrow to its caller with no
// annotation. This is only observable under TU-wide inference.

struct Obj {};
void use(Obj *);

// Unannotated, exchange-shaped: returns the old pointer that was held in `slot`.
Obj *exchange_ptr(Obj *&slot, Obj *newVal) {
  Obj *old = slot;
  slot = newVal;
  return old;
}

// The returned pointer borrows the pointee of `slot`, so returning it past that
// object's scope is a use-after-scope -- detected once `exchange_ptr`'s
// parameter is inferred lifetimebound.
Obj *dangle() {
  Obj *saved;
  {
    Obj local;
    Obj *p = &local; // expected-warning {{stack memory associated with local variable 'local' is returned}}
    saved = exchange_ptr(p, nullptr); // expected-note {{result of call to 'exchange_ptr' aliases the storage of local variable 'local'}}
  }
  return saved; // expected-note {{returned here}}
}

// Borrowing from a non-local source is fine: no false positive.
Obj g;
Obj *no_false_positive() {
  Obj *p = &g;
  return exchange_ptr(p, nullptr); // ok
}
