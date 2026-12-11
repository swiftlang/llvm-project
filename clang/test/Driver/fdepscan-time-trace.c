// The time-trace options, -ftime-trace-compress included, reach the
// -cc1depscan job.

// RUN: %clang -fdepscan=inline -ftime-trace=%t.json.zst \
// RUN:   -ftime-trace-granularity=0 -ftime-trace-verbose \
// RUN:   -ftime-trace-compress=none -c %s -o %t.o -### 2>&1 | FileCheck %s

// CHECK: "-cc1depscan"
// CHECK-SAME: "-ftime-trace={{.*}}.json.zst"
// CHECK-SAME: "-ftime-trace-granularity=0"
// CHECK-SAME: "-ftime-trace-verbose"
// CHECK-SAME: "-ftime-trace-compress=none"
// CHECK-SAME: "-cc1-args"
