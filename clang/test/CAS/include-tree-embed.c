// Check that the resources of #embed directives and the results of __has_embed
// checks are captured by the include-tree, so that the cached compilation does
// not need to search for them.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: cd %t/cwd

// RUN: %clang_cc1 -std=c23 -emit-llvm %t/src/t.c -o %t/source.ll \
// RUN:   --embed-dir=%t/embed-dir -dependency-file %t/source.d -MT deps
// RUN: FileCheck %s -input-file %t/source.ll

// RUN: %clang -cc1depscan -o %t/t.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -std=c23 -emit-llvm %t/src/t.c -o %t/tree.ll \
// RUN:   --embed-dir=%t/embed-dir -dependency-file %t/tree.d -MT deps \
// RUN:   -fcas-path %t/cas
// RUN: FileCheck %s -input-file %t/t.rsp -check-prefix=RSP

// The dependency file is written by the scan, which must see the #embed
// directives and __has_embed checks.
// RUN: diff -u %t/source.d %t/tree.d

// RUN: sed -e "s/^.*\"-fcas-include-tree\" \"//" -e "s/\" .*$//" %t/t.rsp \
// RUN:   > %t/include-tree-id
// RUN: clang-cas-test -print-include-tree -cas %t/cas @%t/include-tree-id \
// RUN:   | FileCheck %s -check-prefix=TREE -DPREFIX=%/t

// Move the inputs away and use a different working directory, so that the
// cached compilation can only get them from the include-tree.
// RUN: mv %t/src %t/src.moved
// RUN: mv %t/embed-dir %t/embed-dir.moved
// RUN: mv %t/cwd %t/cwd.moved
// RUN: cd %t
// RUN: %clang @%t/t.rsp
// RUN: diff -u %t/source.ll %t/tree.ll

// CHECK: @quoted = constant [4 x i8] c"abc\0A"
// CHECK: @nested = constant [4 x i8] c"hq!\0A"
// CHECK: @angled = constant [4 x i8] c"ang\0A"
// CHECK: @only_dir = constant [4 x i8] c"dir\0A"
// CHECK: @cwd = constant [4 x i8] c"cwd\0A"
// CHECK: @params = constant [2 x i8] c"bc"
// CHECK: @header = constant [1 x i8] c"#"
// CHECK: @after_skipped_include = constant [4 x i8] c"abc\0A"

// The embed search path is not needed by the cached compilation.
// RSP-NOT: embed-dir

// Like for includes, the offsets are just after the directives.
// TREE: [[PREFIX]]/src/t.c llvmcas://
// TREE-NEXT: 1:1 <built-in> llvmcas://
// TREE-NEXT: 2:1 [[PREFIX]]/src/guarded.h llvmcas://
// TREE-NEXT: 6:1 (Embed) [[PREFIX]]/src/quoted.bin llvmcas://
// TREE-NEXT: 10:1 [[PREFIX]]/src/sub/h.h llvmcas://
// TREE-NEXT: 3:1 (Embed) [[PREFIX]]/src/sub/hq.bin llvmcas://
// TREE: (Embed) [[PREFIX]]/embed-dir/angled.bin llvmcas://
// TREE: (Embed) [[PREFIX]]/embed-dir/only_dir.bin llvmcas://
// TREE: (Embed) ./cwd.bin llvmcas://
// TREE: (Embed) [[PREFIX]]/src/quoted.bin llvmcas://
// TREE: (Embed) [[PREFIX]]/src/guarded.h llvmcas://
// TREE: (Embed) [[PREFIX]]/src/quoted.bin llvmcas://
// TREE-LABEL: Files:
// TREE-NOT: has_only.bin

//--- src/t.c
#include "guarded.h"

// Found relative to the including file.
const char quoted[] = {
#embed "quoted.bin"
};

// Found relative to a header in a different directory.
#include "sub/h.h"

// Found via --embed-dir.
const char angled[] = {
#embed <angled.bin>
};

// Not found relative to the including file, so found via --embed-dir.
const char only_dir[] = {
#embed "only_dir.bin"
};

// Found relative to the working directory.
const char cwd[] = {
#embed "cwd.bin"
};

const char params[] = {
#embed "quoted.bin" clang::offset(1) limit(2)
};

// Embed a file that is also included.
const char header[] = {
#embed "guarded.h" limit(1)
};

// An #embed right after an #include that is skipped, which has no node.
const char after_skipped_include[] = {
#include "guarded.h"
#embed "quoted.bin"
};

#if __has_embed("quoted.bin") != __STDC_EMBED_FOUND__
#error quoted
#endif
// Only checked with __has_embed, so the file is not needed in the include-tree.
#if __has_embed(<has_only.bin>) != __STDC_EMBED_FOUND__
#error has_only
#endif
#if __has_embed("empty.bin") != __STDC_EMBED_EMPTY__
#error empty
#endif
#if __has_embed("quoted.bin" limit(0)) != __STDC_EMBED_EMPTY__
#error limit0
#endif
#if __has_embed("quoted.bin" limit(100)) != __STDC_EMBED_FOUND__
#error limit100
#endif
#if __has_embed("quoted.bin" clang::offset(4)) != __STDC_EMBED_EMPTY__
#error offset
#endif
#if __has_embed("missing.bin") != __STDC_EMBED_NOT_FOUND__
#error missing
#endif
// Unrecognized parameters are handled without a lookup, and do not record a
// result.
#if __has_embed("quoted.bin" unknown::param(1)) != __STDC_EMBED_NOT_FOUND__
#error unrecognized
#endif
// __has_embed and __has_include results are tracked separately.
#if !__has_include("guarded.h") || \
    __has_embed("missing.bin") != __STDC_EMBED_NOT_FOUND__ || \
    __has_include("missing.h") || \
    __has_embed(<angled.bin>) != __STDC_EMBED_FOUND__
#error mixed
#endif

//--- src/guarded.h
#ifndef GUARDED_H
#define GUARDED_H
#endif

//--- src/quoted.bin
abc
//--- src/empty.bin
//--- src/sub/h.h
const char nested[] = {
#embed "hq.bin"
};
#if __has_embed("hq.bin") != __STDC_EMBED_FOUND__
#error nested
#endif

//--- src/sub/hq.bin
hq!
//--- embed-dir/angled.bin
ang
//--- embed-dir/only_dir.bin
dir
//--- embed-dir/has_only.bin
xyz
//--- cwd/cwd.bin
cwd
