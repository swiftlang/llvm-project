// REQUIRES: ondisk_cas

// RUN: rm -rf %t && mkdir -p %t

// RUN: cache-build-session --show-stats \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -c %s -o %t/test.o -Rcompile-job-cache 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=REMARK-MISS,STATS-MISS

// RUN: cache-build-session --show-stats \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -c %s -o %t/test.o -Rcompile-job-cache 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=REMARK-HIT,STATS-HIT

// The remarks are not printed unless enabled explicitly.
// RUN: cache-build-session --show-stats \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -c %s -o %t/test.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=STATS-HIT --implicit-check-not=remark:

// The statistics are printed when the build fails.
// RUN: not cache-build-session --show-stats \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -DERROR -c %s -o %t/error.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=STATS-ERROR

// Statistics are not printed without --show-stats.
// RUN: cache-build-session \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -c %s -o %t/test.o 2>&1 | count 0

// A missing statistics file does not fail the compilation and is not created.
// RUN: env LLVM_CACHE_STATS_FILE=%t/missing.stats \
// RUN:   %clang -fdepscan=inline -Xclang -fcas-path -Xclang %t/cas \
// RUN:   -Werror -c %s -o %t/test.o 2>&1 \
// RUN:   | FileCheck %s --check-prefix=NO-FILE
// RUN: not ls %t/missing.stats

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
// STATS-HIT-NEXT: Compile job cache miss: 0
// STATS-HIT: Average compile job dependency scanning time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT-NEXT: Average compile job cache backend key query time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT-NEXT: Average compile job cache backend key update time (ms): n/a
// STATS-HIT-NEXT: Average compile job cache backend load artifacts time (ms): {{[0-9.]+}} over 1 sample
// STATS-HIT-NEXT: Average compile job cache backend store artifacts time (ms): n/a

// STATS-ERROR: error: E1
// STATS-ERROR: Compile job cache hit: 0
// STATS-ERROR-NEXT: Compile job cache miss: 1

// NO-FILE: warning: compile job cache statistics are not collected: {{.*}}missing.stats

int main() { return 0; }

#ifdef ERROR
#error E1
#endif
