// Check that searching for module maps in subdirectories of search paths is
// off by default on Apple Mach-O platforms and only enabled when explicitly
// requested.

// Darwin platform.
// RUN: %clang -target x86_64-apple-macos10.13 -fmodules %s -### 2>&1 \
// RUN:   | FileCheck --check-prefix=NO-SUBDIRECTORIES %s
// Darwin embedded platform.
// RUN: %clang -target x86_64-apple-none-macho -fmodules %s -### 2>&1 \
// RUN:   | FileCheck --check-prefix=NO-SUBDIRECTORIES %s
// Overriding the default
// RUN: %clang -target x86_64-apple-macos10.13 -fmodules %s -fmodulemap-allow-subdirectory-search -### 2>&1 \
// RUN:   | FileCheck --check-prefix=SEARCH-SUBDIRECTORIES %s
// Explicitly disabled after being enabled.
// RUN: %clang -target x86_64-apple-macos10.13 -fmodules %s -fmodulemap-allow-subdirectory-search \
// RUN:   -fno-modulemap-allow-subdirectory-search -### 2>&1 \
// RUN:   | FileCheck --check-prefix=NO-SUBDIRECTORIES %s

// Non-Darwin platforms.
// RUN: %clang -target x86_64-unknown-unknown-macho -fmodules %s -### 2>&1 \
// RUN:   | FileCheck --check-prefix=SEARCH-SUBDIRECTORIES %s
// RUN: %clang -target i386-unknown-linux -fmodules %s -### 2>&1 \
// RUN:   | FileCheck --check-prefix=SEARCH-SUBDIRECTORIES %s
// RUN: %clang -target x86_64-pc-windows-msvc -fmodules %s -### 2>&1 \
// RUN:   | FileCheck --check-prefix=SEARCH-SUBDIRECTORIES %s

// NO-SUBDIRECTORIES: "-fno-modulemap-allow-subdirectory-search"
// SEARCH-SUBDIRECTORIES-NOT: "-fno-modulemap-allow-subdirectory-search"
