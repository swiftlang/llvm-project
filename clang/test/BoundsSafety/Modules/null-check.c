// Ensure that clang with modules serializes null checks in promoted pointers.

// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t

// Sanity check that f emits null check
// RUN: %clang_cc1 -fbounds-safety -x c -I%t -emit-llvm \
// RUN:     -o - %t/main.c \
// RUN:   | FileCheck %s

// Check null check exists in IR from serialized module
// RUN: %clang_cc1 -fbounds-safety -fmodules -fno-implicit-modules -x c \
// RUN:     -I%t -emit-module \
// RUN:     %t/module.modulemap -fmodule-name=nc \
// RUN:     -o %t/nc.pcm
// RUN: %clang_cc1 -fbounds-safety -fmodules -fno-implicit-modules -x c \
// RUN:     -I%t -emit-llvm -o - %t/main.c \
// RUN:     -fmodule-file=%t/nc.pcm \
// RUN:   | FileCheck %s

// CHECK: boundscheck.null:

//--- module.modulemap
module nc { header "null-check.h" export * }

//--- null-check.h
#ifndef NULL_CHECK_H
#define NULL_CHECK_H

#include <ptrcheck.h>

int f(int *__counted_by_or_null(len) p, int len) {
  int *q = p;
  return q[0];
}

#endif

//--- main.c
#include "null-check.h"
#include <stddef.h>

int g(void) { return f(NULL, 10); }
