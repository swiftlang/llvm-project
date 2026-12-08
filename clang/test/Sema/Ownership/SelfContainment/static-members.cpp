// RUN: %clang_cc1 -fsyntax-only -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// Static data members are not part of the object, so they never contribute to
// its outcome, nor to its triviality.

struct Incomplete;

struct View { // expected-warning {{type 'View' was inferred as 'view'}}
  const int &r; // expected-note {{holds reference field 'r'}}
};

struct OnlyStatic { // expected-warning {{type 'OnlyStatic' was inferred as 'trivially-self-contained'}}
  static int *p;
};

struct StaticReference { // expected-warning {{type 'StaticReference' was inferred as 'self-contained'}}
  int x;
  static const int &r;
};

struct StaticRawPointer { // expected-warning {{type 'StaticRawPointer' was inferred as 'self-contained'}}
  int x;
  static int *p;
};

struct StaticViewValue { // expected-warning {{type 'StaticViewValue' was inferred as 'self-contained'}}
  int x;
  static View v;
};

struct StaticPointerToView { // expected-warning {{type 'StaticPointerToView' was inferred as 'self-contained'}}
  int x;
  static View *v;
};

struct StaticPointerToIncomplete { // expected-warning {{type 'StaticPointerToIncomplete' was inferred as 'self-contained'}}
  int x;
  static Incomplete *p;
};

struct StaticPointerToVoid { // expected-warning {{type 'StaticPointerToVoid' was inferred as 'self-contained'}}
  int x;
  static void *p;
};

struct StaticSelfPointer { // expected-warning {{type 'StaticSelfPointer' was inferred as 'self-contained'}}
  int x;
  static StaticSelfPointer *head;
};
