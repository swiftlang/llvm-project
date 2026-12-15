// RUN: %clang_cc1 -fsyntax-only -verify %s
// expected-no-diagnostics

// Make sure that we don't hit erroneously query getPPCachedActions() in
// unevaluated macro expansions

#define M (1)
#define F(x) (x)

#if 0 && M
#error not evaluated
#endif

#if 1 || M
#else
#error not evaluated
#endif

#if 1 ? 1 : M
#else
#error not evaluated
#endif

#if 0 && F(1)
#error not evaluated
#endif
