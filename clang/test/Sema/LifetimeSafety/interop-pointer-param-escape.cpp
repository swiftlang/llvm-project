// RUN: %clang_cc1 -std=c++17 -fsyntax-only -Rinterop-type-inference-pointer-param-escape -verify %s

int *ret(int *&p) { // expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes through return}}
  return p; // expected-note {{param returned here}}
}

struct S {
  int *f; // expected-note {{escapes to this field}}
  void set(int *&p) { // expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes to field 'f'}}
    f = p;
  }
};

int *g; // expected-note {{escapes to this global storage}}
void glob(int *&p) { // expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes to global 'g'}}
  g = p;
}

void to_param(int *&p, int *&q) { // expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes to parameter 'q'}} expected-note {{escapes to this parameter}}
  q = p;
}

struct [[gsl::Pointer]] V { V(int *); };
struct W : V {
  W(int *&p) : V(p) {} // expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes to the object}} expected-note {{escapes to the object}}
};

// The referenced pointer itself escapes, besides the object it points to.
int *&ref(int *&p) { // expected-remark-re {{{{^}}the pointer referenced by parameter 'p' escapes through return}} expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes through return}}
  return p; // expected-note 2 {{param returned here}}
}

int **gp; // expected-note 2 {{escapes to this global storage}}
void glob_ptr(int *&p) { // expected-remark-re {{{{^}}the pointer referenced by parameter 'p' escapes to global 'gp'}} expected-remark {{the object pointed to by the pointer referenced by parameter 'p' escapes to global 'gp'}}
  gp = &p;
}

// No escape.
void use(int *&p) { *p = 0; }

// The pointer of `p` is overwritten before any escape.
int *kill(int *&p, int *x) {
  p = x;
  return nullptr;
}
