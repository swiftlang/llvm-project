// The destructor heuristic needs the lifetime safety analysis, so the analysis
// runs even if only the ownership inference is enabled; it then reports nothing
// of its own. Enabled lifetime safety warnings are reported exactly once, in
// both the per-function and the translation-unit mode.

// RUN: %clang_cc1 -fsyntax-only -Wtype-ownership -Wtype-ownership-suggestions -verify=ownership %s
// RUN: %clang_cc1 -fsyntax-only -Wtype-ownership -Wtype-ownership-suggestions -Wlifetime-safety -Wno-dangling -verify=ownership,lifetime %s
// RUN: %clang_cc1 -fsyntax-only -fexperimental-lifetime-safety-tu-analysis -Wtype-ownership -Wtype-ownership-suggestions -Wlifetime-safety -Wno-dangling -verify=ownership,lifetime %s

struct Counted {
  // ownership-warning@-1 {{type 'Counted' was inferred as 'self-contained'}}
  int x;
};

// The destructor releases the field, which is found by the lifetime safety
// analysis even though no lifetime safety warning was asked for.
struct Owner { // ownership-warning {{type 'Owner' was inferred as 'self-contained'}}
  ~Owner() { delete m_ptr; }
  Counted *m_ptr;
};

void use(int);

void dangling() {
  int *p;
  {
    int x = 0;
    p = &x; // lifetime-warning {{local variable 'x' does not live long enough}}
  } // lifetime-note {{local variable 'x' is destroyed here}}
  use(*p); // lifetime-note {{later used here}}
}
