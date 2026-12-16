# Builds the Swift plugins as one shared library, liblldbPluginSwift, instead
# of linking them into liblldb. PluginManager loads every liblldbPlugin<Name>
# library next to liblldb and calls its lldb_initialize_<Name>().
#
# The plugins still use the lldb_private API. liblldb exports the symbols they
# use, and both link the Swift compiler dylib, so they share one copy of LLVM,
# clang and the Swift compiler.

set(swift_plugin_names
  lldbPluginExpressionParserSwift
  lldbPluginInstrumentationRuntimeSwiftRuntimeReporting
  lldbPluginSwiftLanguage
  lldbPluginSwiftLanguageRuntime
  lldbPluginTypeSystemSwift
  )
# Plugins/OperatingSystem only builds this one with Python.
if (LLDB_ENABLE_PYTHON)
  list(APPEND swift_plugin_names lldbPluginOperatingSystemSwiftTasks)
endif()

# Keep the order of the static plugin list, which is the order the plugins
# were initialized in when they were part of liblldb.
get_property(all_plugins GLOBAL PROPERTY LLDB_PLUGINS)
set(swift_plugins)
foreach(plugin ${all_plugins})
  if (plugin IN_LIST swift_plugin_names)
    list(APPEND swift_plugins ${plugin})
  endif()
endforeach()
foreach(plugin ${swift_plugin_names})
  if (NOT plugin IN_LIST swift_plugins)
    message(FATAL_ERROR "LLDB_BUILD_SWIFT_PLUGIN_DYLIB: ${plugin} isn't a plugin")
  endif()
endforeach()

list(REMOVE_ITEM all_plugins ${swift_plugins})
set_property(GLOBAL PROPERTY LLDB_PLUGINS ${all_plugins})
# For tools that link lldb statically and so can't load liblldbPluginSwift.
set_property(GLOBAL PROPERTY LLDB_SWIFT_DYLIB_PLUGINS ${swift_plugins})

set(LLDB_SWIFT_PLUGINS "")
foreach(plugin ${swift_plugins})
  # Strip lldbPlugin from the plugin name.
  string(SUBSTRING ${plugin} 10 -1 name)
  string(APPEND LLDB_SWIFT_PLUGINS "LLDB_PLUGIN(${name})\n")
endforeach()
configure_file(SwiftPlugins.def.in
  ${CMAKE_CURRENT_BINARY_DIR}/SwiftPlugins.def @ONLY)

# Link the plugins' object files, not their archives, so that the lldb
# libraries they depend on come from liblldb instead of a second copy.
set(swift_plugin_objects)
foreach(plugin ${swift_plugins})
  list(APPEND swift_plugin_objects $<TARGET_OBJECTS:${plugin}>)
endforeach()

# Nothing in this function is specific to script interpreters: it builds a
# plugin that PluginManager loads at runtime and that resolves lldb symbols
# through liblldb, and installs it next to liblldb.
lldb_add_scriptinterpreter_dynamic_library(lldbPluginSwift
  SwiftPlugin.cpp
  ${swift_plugin_objects}

  LINK_LIBS
    liblldb
  )
target_link_libraries(lldbPluginSwift PRIVATE ${LLDB_SWIFT_COMPILER_DYLIB_TARGET})
target_include_directories(lldbPluginSwift PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
add_dependencies(lldbPluginSwift ${swift_plugins})

# lldb_add_scriptinterpreter_dynamic_library() only records the lldb symbols
# that lldbPluginSwift's own sources use, so record the plugins' too.
set(symbol_file
  "${CMAKE_CURRENT_BINARY_DIR}/lldbPluginSwift-plugins.undefined.symbols")
if (LLVM_NM)
  set(nm_exe "${LLVM_NM}")
  set(nm_dep)
else()
  set(nm_exe "$<TARGET_FILE:llvm-nm>")
  set(nm_dep llvm-nm)
endif()
set(extra_args)
if (APPLE)
  list(APPEND extra_args --mach-o)
endif()
add_custom_command(
  OUTPUT ${symbol_file}
  COMMAND "${Python3_EXECUTABLE}"
    ${LLDB_SOURCE_DIR}/scripts/extract-dynamic-script-interpreter-exports.py
    --nm ${nm_exe}
    ${extra_args}
    # Plugin classes outside the lldb_private namespace.
    --class DWARFASTParserClang
    --class ThreadMemory
    -o ${symbol_file}
    ${swift_plugin_objects}
  DEPENDS
    ${LLDB_SOURCE_DIR}/scripts/extract-dynamic-script-interpreter-exports.py
    ${swift_plugin_objects}
    ${nm_dep}
  COMMAND_EXPAND_LISTS
  VERBATIM
  COMMENT "Extracting LLDB symbols required by the Swift plugins"
  )
add_custom_target(lldbPluginSwift-plugins-exports DEPENDS ${symbol_file})
set_target_properties(lldbPluginSwift-plugins-exports PROPERTIES
  FOLDER "LLDB/API")
set_property(GLOBAL APPEND PROPERTY
  LLDB_DYNAMIC_SCRIPTINTERPRETER_SYMBOL_FILES ${symbol_file})
