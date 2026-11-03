// RUN: %clang_cc1 -fsyntax-only -x objective-c++ -Wtype-ownership -Wtype-ownership-suggestions -verify %s

// The lifetime safety analysis is not available for Objective-C, so the effect
// of the destructor on the raw-pointer field is unknown.

struct Owner { // expected-warning {{could not infer the self-containment of type 'Owner'}}
  ~Owner() { delete m_ptr; }
  int *m_ptr; // expected-note {{holds unmanaged raw-pointer field 'm_ptr'}}
};
