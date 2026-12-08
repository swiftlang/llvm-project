// RUN: %clang_cc1 -fsyntax-only -fbounds-safety -Weverything -verify=none %s
// RUN: %clang_cc1 -fsyntax-only -fbounds-safety -Weverything -Wbounds-safety-unsafe-forges -verify=user %s

// -Weverything must not enable -Wbounds-safety-unsafe-forges; it has to be
// requested explicitly.

// none-no-diagnostics
#include <ptrcheck.h>

int *__single f(int *p);
int *__single f(int *p) {
  return __unsafe_forge_single(int *, p); // user-warning {{use of '__unsafe_forge_single' is unsafe}}
}
