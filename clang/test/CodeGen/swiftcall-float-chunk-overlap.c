// RUN: %clang_cc1 -no-enable-noundef-analysis -triple arm64-apple-ios9 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -no-enable-noundef-analysis -triple x86_64-apple-darwin10 -emit-llvm -o - %s | FileCheck %s

// Opaque integer ranges that share a pointer-sized chunk with a floating-point
// field must not be widened so that they overlap that field.

#define SWIFTCALL __attribute__((swiftcall))

// 'c' and 'd' cover bytes 10..13; widening them to an i64 at offset 8 would
// overlap 'b'.
struct trailing_ints {
  unsigned long long a;
  _Float16 b;
  unsigned short c;
  unsigned char d;
};

// CHECK-LABEL: define swiftcc { i64, half, i16, i8 } @pass_trailing_ints(i64 %0, half %1, i16 %2, i8 %3)
SWIFTCALL struct trailing_ints pass_trailing_ints(struct trailing_ints x) {
  return x;
}

// 'a' and 'b' cover bytes 0..5; widening them to an i64 would overlap 'c' at
// offset 6.
struct leading_ints {
  unsigned int a;
  unsigned char b;
  _Float16 c;
};

// CHECK-LABEL: define swiftcc { i32, i8, half } @pass_leading_ints(i32 %0, i8 %1, half %2)
SWIFTCALL struct leading_ints pass_leading_ints(struct leading_ints x) {
  return x;
}
