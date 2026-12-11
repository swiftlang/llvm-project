// For now, take out this warning from -Weverything. See rdar://194781300

// DEFINE: %{common} = -fsyntax-only -std=c++20 -Wno-c++98-compat -Wno-c++98-compat-pedantic -Wno-unused
//
// RUN: %clang_cc1 %{common} -Weverything -verify=none %s
// RUN: %clang_cc1 %{common} -Weverything -Wlifetime-safety-noescape -verify=enabled %s
// RUN: %clang_cc1 %{common} -Weverything -Wlifetime-safety-annotation-verification -verify=enabled %s
// RUN: %clang_cc1 %{common} -Weverything \
// RUN:      -Wlifetime-safety-noescape \
// RUN:   -Wno-lifetime-safety-noescape -verify=none %s
// RUN: %clang_cc1 %{common} -Wlifetime-safety-noescape -verify=enabled %s

// none-no-diagnostics

struct S {
  const int *field; // enabled-note 2 {{escapes to this field}}

  void store(const int &x [[clang::lifetime_capture_by_this]]);

  void to_field(const int &n [[clang::noescape]]) { // enabled-warning {{parameter is marked [[clang::noescape]] but escapes}}
    field = &n;
  }

  void to_object(const int &n [[clang::noescape]]) { // enabled-warning {{parameter is marked [[clang::noescape]] but escapes}} \
                                                     // enabled-note {{escapes to the object}}
    store(n);
  }

  // The analysis runs because the warning is enabled where the function
  // begins, but at the report location only -Weverything would enable it.
#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wlifetime-safety-noescape"
  void pragma_scoped_to_field(
#pragma clang diagnostic pop
      const int &n [[clang::noescape]]) { // enabled-warning {{parameter is marked [[clang::noescape]] but escapes}}
    field = &n;
  }

#pragma clang diagnostic push
#pragma clang diagnostic warning "-Wlifetime-safety-noescape"
  void pragma_scoped_to_object( // enabled-note {{escapes to the object}}
#pragma clang diagnostic pop
      const int &n [[clang::noescape]]) { // enabled-warning {{parameter is marked [[clang::noescape]] but escapes}}
    store(n);
  }
};
