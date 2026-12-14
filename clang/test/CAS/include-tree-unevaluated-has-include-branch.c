// Check that an unevaluated __has_include does not shift the results the cached
// compilation reads from the include-tree: a later check must pick the same
// branch.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -emit-llvm %t/t.c -o %t/source.ll
// RUN: %clang -cc1depscan -o %t/t.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -emit-llvm %t/t.c -o %t/tree.ll -fcas-path %t/cas
// RUN: %clang @%t/t.rsp
// RUN: diff -u %t/source.ll %t/tree.ll
// RUN: FileCheck %s -input-file %t/tree.ll

// CHECK: @live = global i32 1

//--- t.c
#if 0 && __has_include("skipped.h")
#endif
#if __has_include("live.h")
int live = 1;
#else
int live = 2;
#endif

//--- live.h
