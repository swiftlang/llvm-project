// For now, take out this warning from -Weverything. See rdar://194779807

// DEFINE: %{common} = -fsyntax-only -std=c++20 -Wno-c++98-compat -Wno-c++98-compat-pedantic -Wno-unused -Wno-unused-parameter
//
// RUN: %clang_cc1 %{common} -Weverything -verify=none %s
// RUN: %clang_cc1 %{common} -Weverything -Wlifetime-safety-capture-by-violation -verify=enabled %s
// RUN: %clang_cc1 %{common} -Weverything -Wlifetime-safety-annotation-verification -verify=enabled %s
// RUN: %clang_cc1 %{common} -Weverything \
// RUN:      -Wlifetime-safety-capture-by-violation \
// RUN:   -Wno-lifetime-safety-capture-by-violation -verify=none %s
// RUN: %clang_cc1 %{common} -Wlifetime-safety-capture-by-violation -verify=enabled %s

// none-no-diagnostics

struct Cap {
  const int *p;
};

struct S {
  const int *field; // enabled-note 2 {{escapes to this field}}

  void field_store(Cap &c, const int &x [[clang::lifetime_capture_by(c)]]) { // enabled-warning {{'x' is captured by this object but is not marked [[clang::lifetime_capture_by_this]]}}
    field = &x;
  }

  // The analysis runs because the warning is enabled where the function
  // begins, but at the report location only -Weverything would enable it.
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wlifetime-safety-capture-by-violation"
  void pragma_scoped(Cap &c,
#pragma clang diagnostic pop
                     const int &x [[clang::lifetime_capture_by(c)]]) { // enabled-warning {{'x' is captured by this object but is not marked [[clang::lifetime_capture_by_this]]}}
    field = &x;
  }
};
