// RUN: %clang_cc1 -fsyntax-only -I %S/Inputs -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// Ping and Pong reach each other through the element type of Holder.
// The cycle alone doesn't make them less self-contained.

#include "RealOwnershipAnnotations.h"

template <class T> struct SWIFT_SELF_CONTAINED_IF(T) Holder { // expected-warning 2 {{was inferred as 'self-contained'}}
  unsigned size;
};

struct Pong;
struct Ping { Holder<Pong> m; }; // expected-warning {{type 'Ping' was inferred as 'self-contained'}}
struct Pong { Holder<Ping> m; }; // expected-warning {{type 'Pong' was inferred as 'self-contained'}}

Holder<Ping> hp;
