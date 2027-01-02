// RUN: %clang_cc1 -fsyntax-only -fbounds-safety -verify %s
// RUN: %clang_cc1 -fsyntax-only -fbounds-safety -x objective-c -fexperimental-bounds-safety-objc -verify %s

#include <ptrcheck.h>

void *malloc(unsigned long);

struct flexible {
    int count;
    int elems[__counted_by(count)];
};

struct not_flexible {
    int count;
    int elems[10];
};

struct flexible *make_flexible(int n) {
  struct flexible *__single p =
      malloc(sizeof(struct flexible) + n * sizeof(int));
  // expected-warning@-1 {{assigning the result of 'malloc' to 'struct flexible *__single' requires bounds-checking against the count field of 'flexible', incurring a read of that field while it is still uninitialized}}
  // expected-note@-2 {{use '__bidi_indexable' instead to defer the bounds check until the count has been initialized}}
  return p;
}

void assign_flexible(int n) {
  struct flexible *__single p;
  p = malloc(sizeof(struct flexible) + n * sizeof(int));
  // expected-warning@-1 {{assigning the result of 'malloc' to 'struct flexible *__single' requires bounds-checking against the count field of 'flexible', incurring a read of that field while it is still uninitialized}}
  // expected-note@-2 {{use '__bidi_indexable' instead to defer the bounds check until the count has been initialized}}
}

struct flexible *make_flexible_bidi(int n) {
  struct flexible *__bidi_indexable p =
      malloc(sizeof(struct flexible) + n * sizeof(int));
  return p;
}

// No flexible array member: no warning, regardless of '__single'.
struct not_flexible *make_not_flexible(void) {
  struct not_flexible *__single p = malloc(sizeof(struct not_flexible));
  return p;
}

struct flexible *copy_flexible(struct flexible *__bidi_indexable src) {
  struct flexible *__single p = src;
  return p;
}
