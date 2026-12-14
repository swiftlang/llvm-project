// Check that an unevaluated __has_include does not shift the results the cached
// compilation reads from the include-tree: a later check must keep its result.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -emit-llvm %t/t.c -o %t/source.ll
// RUN: %clang -cc1depscan -o %t/t.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -emit-llvm %t/t.c -o %t/tree.ll -fcas-path %t/cas
// RUN: %clang @%t/t.rsp
// RUN: diff -u %t/source.ll %t/tree.ll

//--- t.c
#if 0 && __has_include("skipped.h")
#endif
#if !__has_include("live.h")
#error live.h not found
#endif
int x;

//--- live.h
