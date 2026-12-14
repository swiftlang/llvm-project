// Check that the cached compilation of a file that includes a builtin header
// works. The builtin headers check __has_include_next in the right-hand side of
// a '&&' that is not evaluated on most targets.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -emit-llvm %t/t.c -o %t/source.ll
// RUN: %clang -cc1depscan -o %t/t.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -emit-llvm %t/t.c -o %t/tree.ll -fcas-path %t/cas \
// RUN:   -internal-isystem %clang-resource-dir/include
// RUN: %clang @%t/t.rsp
// RUN: diff -u %t/source.ll %t/tree.ll

//--- t.c
#include <stddef.h>
size_t x;
