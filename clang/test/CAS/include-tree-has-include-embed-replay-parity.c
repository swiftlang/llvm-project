// RUN: rm -rf %t
// RUN: split-file %s %t

// The source must hold when compiled directly, otherwise it proves nothing.
// RUN: %clang_cc1 -std=c23 -fsyntax-only -I %t/inc %t/t.c

// RUN: %clang -cc1depscan -o %t/t.rsp -fdepscan=inline -cc1-args \
// RUN:   -cc1 -std=c23 -fsyntax-only -I %t/inc %t/t.c -fcas-path %t/cas
// RUN: FileCheck %s -input-file %t/t.rsp
// RUN: %clang @%t/t.rsp

// CHECK: -fcas-include-tree

// We're trying to detect desyncs between the recording phase of the
// preprocessor and the subsequent use of values from the cache.
// While trying to be "generic" it's still geared around the specific case
// of unevaluated operands being skipped by the recorder, but then being
// identified as unneeded _after_ the cache has been queried.

//--- t.c
#if !__has_include("present.h")
#error present.h must be found
#endif
#include "first.h"
#if __has_include("absent.h")
#error mismatch between recorder and cacheL we shouldn't find absent
#endif
#include "second.h"
#include "guarded.h"
#if !__has_embed("present.bin")
#error mismatch between recorder and cacheL we should find present
#endif

#include "guarded.h"
#include "first.h"
#if __has_embed("absent.bin")
#error mismatch between recorder and cacheL we shouldn't find absent
#endif
#if 0 && __has_include("absent.h")
#endif

// Make sure we handle includes wrapped in <>s
#if __has_include(<absent_angled.h>)
#error mismatch between recorder and cacheL we shouldn't find absent
#endif
#if !__has_include(<present_angled.h>)
#error mismatch between recorder and cacheL we should find present
#endif
int x;

//--- first.h
#if 0 && __has_include("absent.h")
#endif
#if !__has_include("present.h")
#error mismatch between recorder and cacheL we should find present
#endif
#if __has_include("absent.h")
#error mismatch between recorder and cacheL we shouldn't find absent
#endif
#if __has_embed("absent.bin")
#error mismatch between recorder and cacheL we shouldn't find absent
#endif
// Make sure we handle includes wrapped in <>s
#if !__has_include(<present_angled.h>)
#error mismatch between recorder and cacheL we should find present_angle
#endif

//--- second.h
#if __has_include("absent.h")
#error absent.h must not be found
#endif
#include "third.h"
#if !__has_embed("present.bin")
#error present.bin must be found
#endif
#if 1 || __has_embed("absent.bin")
#endif
#if !__has_include("present.h")
#error present.h must be found
#endif

//--- third.h
#if !__has_include("present.h")
#error present.h must be found
#endif
// Make sure we handle includes wrapped in <>s
#if __has_include(<absent_angled.h>)
#error absent_angled.h must not be found
#endif

//--- guarded.h
#ifndef GUARDED_H
#define GUARDED_H
#if __has_include("absent.h")
#error absent.h must not be found
#endif
#endif

//--- present.h

//--- inc/present_angled.h

//--- present.bin
abc
