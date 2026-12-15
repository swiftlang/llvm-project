// RUN: %clang_cc1 -fsyntax-only -I %S/Inputs -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// The C counterpart of self-contained-if-malformed.cpp: C records are never templates.

#include "RealOwnershipAnnotations.h"

// expected-warning@+2 {{conditional self-containment may only be declared on a class template}}
// expected-warning@+1 {{type 'CRecord' was inferred as 'self-contained'}}
struct SWIFT_SELF_CONTAINED_IF(T) CRecord {
  int x;
};
