// Check that the resources of #embed directives and the results of __has_embed
// checks are part of the cache key when caching with include-tree.

// RUN: rm -rf %t
// RUN: split-file %s %t

// RUN: %clang -cc1depscan -o %t/t1.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -std=c23 -emit-llvm %t/t.c -o %t/t.ll -fcas-path %t/cas
// RUN: %clang @%t/t1.rsp -Rcompile-job-cache 2>&1 | FileCheck %s -check-prefix=MISS
// RUN: FileCheck %s -input-file %t/t.ll -check-prefix=OUT1

// RUN: rm %t/t.ll
// RUN: %clang @%t/t1.rsp -Rcompile-job-cache 2>&1 | FileCheck %s -check-prefix=HIT
// RUN: FileCheck %s -input-file %t/t.ll -check-prefix=OUT1

// Changing the contents of an embedded resource changes the cache key.
// RUN: echo -n xyz > %t/data.bin
// RUN: %clang -cc1depscan -o %t/t2.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -std=c23 -emit-llvm %t/t.c -o %t/t.ll -fcas-path %t/cas
// RUN: %clang @%t/t2.rsp -Rcompile-job-cache 2>&1 | FileCheck %s -check-prefix=MISS
// RUN: FileCheck %s -input-file %t/t.ll -check-prefix=OUT2

// Changing the result of a __has_embed check changes the cache key, even though
// the resource is not otherwise part of the include-tree.
// RUN: echo -n > %t/probe.bin
// RUN: %clang -cc1depscan -o %t/t3.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -std=c23 -emit-llvm %t/t.c -o %t/t.ll -fcas-path %t/cas
// RUN: %clang @%t/t3.rsp -Rcompile-job-cache 2>&1 | FileCheck %s -check-prefix=MISS
// RUN: FileCheck %s -input-file %t/t.ll -check-prefix=OUT3

// MISS: remark: compile job cache miss for
// HIT: remark: compile job cache hit for

// OUT1: @data = constant [3 x i8] c"abc"
// OUT1: @probe = global i32 1

// OUT2: @data = constant [3 x i8] c"xyz"
// OUT2: @probe = global i32 1

// OUT3: @data = constant [3 x i8] c"xyz"
// OUT3: @probe = global i32 2

//--- t.c
const char data[] = {
#embed "data.bin" limit(3)
};

#if __has_embed("probe.bin") == __STDC_EMBED_FOUND__
int probe = 1;
#elif __has_embed("probe.bin") == __STDC_EMBED_EMPTY__
int probe = 2;
#endif

//--- data.bin
abc
//--- probe.bin
not empty
