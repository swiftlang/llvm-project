//===----------------------------------------------------------------------===//
//
// This source file is part of the Swift.org open source project
//
// Copyright (c) 2026 Apple Inc. and the Swift project authors
// Licensed under Apache License v2.0 with Runtime Library Exception
//
// See https://swift.org/LICENSE.txt for license information
// See https://swift.org/CONTRIBUTORS.txt for the list of Swift project authors
//
//===----------------------------------------------------------------------===//
//
// The entry points of liblldbPluginSwift, the shared library that contains the
// Swift plugins. PluginManager loads it at runtime and calls them.
//
//===----------------------------------------------------------------------===//

#include "lldb/Core/PluginManager.h"

#include <dlfcn.h>

#define LLDB_PLUGIN(p) LLDB_PLUGIN_DECLARE(p)
#include "SwiftPlugins.def"

/// Keeps this library loaded until the process exits.
///
/// Clients don't have to call SBDebugger::Terminate(), so liblldb's static
/// objects may still hold callbacks into the plugins when they're destroyed at
/// exit, and llvm::sys::DynamicLibrary closes the libraries it opened before
/// that.
static void KeepLoaded() {
  Dl_info info;
  if (dladdr(reinterpret_cast<void *>(&KeepLoaded), &info) && info.dli_fname)
    dlopen(info.dli_fname, RTLD_NOLOAD | RTLD_NODELETE);
}

extern "C" bool lldb_initialize_Swift() {
  KeepLoaded();
#define LLDB_PLUGIN(p) LLDB_PLUGIN_INITIALIZE(p);
#include "SwiftPlugins.def"
  return true;
}

extern "C" void lldb_terminate_Swift() {
#define LLDB_PLUGIN(p) LLDB_PLUGIN_TERMINATE(p);
#include "SwiftPlugins.def"
}
