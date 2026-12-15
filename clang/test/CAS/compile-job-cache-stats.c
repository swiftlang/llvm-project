// REQUIRES: ondisk_cas

// RUN: rm -rf %t && mkdir -p %t

// RUN: llvm-cas show-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-NONE
// RUN: llvm-cas zero-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-NONE

// RUN: env LLVM_CACHE_CAS_STATS=1 LLVM_CACHE_CAS_PATH=%t/cas \
// RUN:   %clang-cache %clang -c %s -o %t/test.o -Rcompile-job-cache 2>&1 \
// RUN:   | FileCheck %s --check-prefix=REMARK-MISS
// RUN: llvm-cas show-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-MISS

// RUN: env LLVM_CACHE_CAS_STATS=1 LLVM_CACHE_CAS_PATH=%t/cas \
// RUN:   %clang-cache %clang -c %s -o %t/test.o -Rcompile-job-cache 2>&1 \
// RUN:   | FileCheck %s --check-prefix=REMARK-HIT
// RUN: llvm-cas show-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-HIT

// The remarks are not printed unless enabled explicitly.
// RUN: env LLVM_CACHE_CAS_STATS=1 LLVM_CACHE_CAS_PATH=%t/cas \
// RUN:   %clang-cache %clang -c %s -o %t/test.o 2>&1 \
// RUN:   | FileCheck %s --allow-empty --check-prefix=NO-REMARKS
// RUN: llvm-cas show-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-HIT2

// Statistics are not collected without LLVM_CACHE_CAS_STATS set.
// RUN: env LLVM_CACHE_CAS_PATH=%t/cas \
// RUN:   %clang-cache %clang -c %s -o %t/test.o
// RUN: llvm-cas show-stats --cas %t/cas | FileCheck %s --check-prefix=STATS-HIT2

// RUN: llvm-cas zero-stats --cas %t/cas | FileCheck %s --check-prefix=ZERO-STATS

// RUN: llvm-cas show-stats --cas %t/cas \
// RUN:   | FileCheck %s --check-prefix=STATS-AFTER-ZERO

// STATS-NONE: Cache location: {{.*}}cas
// STATS-NONE-NEXT: No statistics

// REMARK-MISS-NOT: time:
// REMARK-MISS: remark: compile job cache miss for
// REMARK-MISS-NOT: time:

// STATS-MISS: Compile job cache hit: 0
// STATS-MISS-NEXT: Compile job cache miss: 1
// STATS-MISS: Average compile job dependency scanning time (ms): {{[0-9.]+}} over 1 sample
// STATS-MISS-NEXT: Average compile job cache backend key query time (ms): {{[0-9.]+}} over 1 sample
// STATS-MISS-NEXT: Average compile job cache backend key update time (ms): {{[0-9.]+}} over 1 sample
// STATS-MISS-NEXT: Average compile job cache backend load artifacts time (ms): n/a
// STATS-MISS-NEXT: Average compile job cache backend store artifacts time (ms): {{[0-9.]+}} over 1 sample

// REMARK-HIT-NOT: time:
// REMARK-HIT: remark: compile job cache hit for
// REMARK-HIT-NOT: time:

// STATS-HIT: Compile job cache hit: 1
// STATS-HIT-NEXT: Compile job cache miss: 1
// STATS-HIT: Average compile job dependency scanning time (ms): {{[0-9.]+}} over 2 samples
// STATS-HIT-NEXT: Average compile job cache backend key query time (ms): {{[0-9.]+}} over 2 samples
// STATS-HIT-NEXT: Average compile job cache backend key update time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT-NEXT: Average compile job cache backend load artifacts time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT-NEXT: Average compile job cache backend store artifacts time (ms): {{[0-9.]+}} over 1 sample

// NO-REMARKS-NOT: remark:

// STATS-HIT2: Compile job cache hit: 2
// STATS-HIT2-NEXT: Compile job cache miss: 1
// STATS-HIT2: Average compile job dependency scanning time (ms): {{[0-9.]+}} over 3 samples
// STATS-HIT2-NEXT: Average compile job cache backend key query time (ms): {{[0-9.]+}} over 3 samples
// STATS-HIT2-NEXT: Average compile job cache backend key update time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT2-NEXT: Average compile job cache backend load artifacts time (ms): {{[0-9.]+}} over 2 samples
// STATS-HIT2-NEXT: Average compile job cache backend store artifacts time (ms): {{[0-9.]+}} over 1 sample

// ZERO-STATS: Cache location: {{.*}}cas
// ZERO-STATS-NEXT: Statistics zeroed

// STATS-AFTER-ZERO: Compile job cache hit: 0
// STATS-AFTER-ZERO-NEXT: Compile job cache miss: 0
// STATS-AFTER-ZERO: Average compile job dependency scanning time (ms): n/a
// STATS-AFTER-ZERO-NEXT: Average compile job cache backend key query time (ms): n/a
// STATS-AFTER-ZERO-NEXT: Average compile job cache backend key update time (ms): n/a
// STATS-AFTER-ZERO-NEXT: Average compile job cache backend load artifacts time (ms): n/a
// STATS-AFTER-ZERO-NEXT: Average compile job cache backend store artifacts time (ms): n/a

int main() { return 0; }
