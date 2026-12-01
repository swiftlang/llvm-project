// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++11 -emit-llvm -o - %s | FileCheck %s

// Assigning a const scoped enum with bool underlying type to a bit-field
// used to assert in EmitConversionToBool.
enum class E : bool { No, Yes };
struct S {
  E e : 1;
};

// CHECK-LABEL: define{{.*}} void @_Z1fR1SRKS_
// CHECK: ret void
void f(S &a, const S &b) { a.e = b.e; }
