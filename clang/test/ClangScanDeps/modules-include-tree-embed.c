// Check #embed and __has_embed in a module with include-tree.

// REQUIRES: ondisk_cas

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: sed -e "s|DIR|%/t|g" %t/cdb.json.template > %t/cdb.json

// RUN: clang-scan-deps -compilation-database %t/cdb.json \
// RUN:   -cas-path %t/cas -module-files-dir %t/outputs \
// RUN:   -format experimental-include-tree-full -mode preprocess-dependency-directives \
// RUN:   > %t/deps.json

// RUN: %deps-to-rsp %t/deps.json --module-name Mod > %t/Mod.rsp
// RUN: %deps-to-rsp %t/deps.json --tu-index 0 > %t/tu.rsp
// RUN: FileCheck %s -input-file %t/Mod.rsp -check-prefix=RSP

// The embed search path is not needed by the module build.
// RSP-NOT: embed-dir

// RUN: cat %t/Mod.rsp | sed -E 's|.*"-fcas-include-tree" "(llvmcas://[[:xdigit:]]+)".*|\1|' > %t/Mod.casid
// RUN: clang-cas-test -cas %t/cas -print-include-tree @%t/Mod.casid | FileCheck %s -DPREFIX=%/t -check-prefix=TREE

// TREE:      [[PREFIX]]/modules/mod.h llvmcas://
// TREE-NEXT:   Submodule: Mod
// TREE-NEXT:   3:1 (Embed) [[PREFIX]]/modules/mod_data.bin llvmcas://
// TREE-NEXT:   6:1 (Embed) [[PREFIX]]/embed-dir/dir_data.bin llvmcas://
// TREE-LABEL: Files:
// TREE-NOT: mod_probe.bin

// Move the inputs away, so that the builds can only get them from the CAS.
// RUN: mv %t/modules %t/modules.moved
// RUN: mv %t/embed-dir %t/embed-dir.moved
// RUN: mv %t/tu.c %t/tu.c.moved

// RUN: %clang @%t/Mod.rsp
// RUN: %clang @%t/tu.rsp
// RUN: FileCheck %s -input-file %t/tu.ll

// CHECK: @mod_data = internal constant [3 x i8] c"mod"
// CHECK: @mod_dir_data = internal constant [3 x i8] c"dir"
// CHECK: @tu_probe = {{.*}}global i32 1

//--- cdb.json.template
[{
  "file": "DIR/tu.c",
  "directory": "DIR",
  "command": "clang -std=c23 -fmodules -fimplicit-module-maps -fmodules-cache-path=DIR/cache -I DIR/modules --embed-dir=DIR/embed-dir -S -emit-llvm DIR/tu.c -o DIR/tu.ll"
}]

//--- modules/module.modulemap
module Mod { header "mod.h" }

//--- modules/mod.h
static const char mod_data[] = {
#embed "mod_data.bin" limit(3)
};
static const char mod_dir_data[] = {
#embed <dir_data.bin> limit(3)
};
#if __has_embed("mod_probe.bin") == __STDC_EMBED_FOUND__
#define MOD_PROBE 1
#else
#define MOD_PROBE 0
#endif

//--- modules/mod_data.bin
mod
//--- modules/mod_probe.bin
probe
//--- embed-dir/dir_data.bin
dir

//--- tu.c
#include "mod.h"
const char *tu_data = mod_data;
const char *tu_dir_data = mod_dir_data;
int tu_probe = MOD_PROBE;
