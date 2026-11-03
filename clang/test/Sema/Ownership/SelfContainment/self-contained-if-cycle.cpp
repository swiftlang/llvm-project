// RUN: %clang_cc1 -fsyntax-only -Wtype-ownership -Wtype-ownership-suggestions %s -verify

// Regression test: a SELF_CONTAINED_IF container decomposes to its element
// type, so two such containers that refer to each other's enclosing record
// (Ping holds Holder<Pong>, Pong holds Holder<Ping>) make the inference
// mutually recursive.
// This test passes if clang terminates.
// A dependency cycle alone doesn't make a record less self-contained.
#define SELF_CONTAINED_IF(...) \
  __attribute__((swift_attr("escapable_if:" #__VA_ARGS__)))

template <class T> struct SELF_CONTAINED_IF(T) Holder { // expected-warning 2 {{was inferred as 'self-contained'}}
  void *storage;
  ~Holder();
};

struct Pong;
struct Ping { Holder<Pong> m; }; // expected-warning {{type 'Ping' was inferred as 'self-contained'}}
struct Pong { Holder<Ping> m; }; // expected-warning {{type 'Pong' was inferred as 'self-contained'}}

Holder<Ping> hp;
