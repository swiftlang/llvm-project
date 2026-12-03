// RUN: %clang_cc1 -std=c++20 -ast-dump %s | FileCheck --check-prefix=AST %s
// RUN: %clang_cc1 -std=c++20 -triple x86_64-apple-macosx -O1 -disable-llvm-passes \
// RUN:   -emit-llvm -o - %s | FileCheck --check-prefix=IR --implicit-check-not='captures(address)' %s

// SWIFT_NOESCAPE is a Swift-only annotation: unlike [[clang::noescape]], it
// does not change the canonical function type, its mangling, or the generated
// code.

#include <swift/bridging.h>

template <class T> void takesType() {}

// AST-LABEL: FunctionDecl {{.*}} declPosition 'void (int *)'
// AST-NEXT:    ParmVarDecl {{.*}} p 'int *'
// AST-NEXT:      SwiftAttrAttr {{.*}} "noescape"
// IR: define void @_Z12declPositionPi(ptr noundef %p)
void declPosition(int *p SWIFT_NOESCAPE) {}
// IR: define weak_odr void @_Z9takesTypeIFvPiEEvv()
template void takesType<decltype(declPosition)>();

// In type position, the annotation is only sugar on the parameter's type, and
// Swift ignores it.
// AST-LABEL: FunctionDecl {{.*}} typePosition 'void (SWIFT_NOESCAPE int *)'
// AST-NEXT:    ParmVarDecl {{.*}} p 'SWIFT_NOESCAPE int *':'int *'
// IR: define void @_Z12typePositionPi(ptr noundef %p)
void typePosition(int * SWIFT_NOESCAPE p) {}
static_assert(__is_same(decltype(typePosition), decltype(declPosition)));

struct S {
  // AST-LABEL: CXXMethodDecl {{.*}} method 'void (const int &) const'
  // AST-NEXT:    ParmVarDecl {{.*}} r 'const int &'
  // AST-NEXT:      SwiftAttrAttr {{.*}} "noescape"
  // AST-NEXT:    SwiftAttrAttr {{.*}} "noescape"
  void method(const int &r SWIFT_NOESCAPE) const SWIFT_NOESCAPE;
};

void use(S &s, int &r) { s.method(r); }
// IR: declare void @_ZNK1S6methodERKi(ptr {{[^,]*}}, ptr {{[^,]*}})
