// RUN: %clang_cc1 -std=c++11 -ast-dump %s | FileCheck %s

// The pointee type is substituted in instantiations.
template <typename T> struct [[gsl::Pointer(T)]] P { T *p; };
template <typename T> struct [[gsl::Owner(T)]] O { T *p; };
void use() {
  P<int> p;
  O<char> o;
}
// CHECK: ClassTemplateSpecializationDecl {{.*}} struct P definition
// CHECK: PointerAttr {{.*}} int
// CHECK: ClassTemplateSpecializationDecl {{.*}} struct O definition
// CHECK: OwnerAttr {{.*}} char
