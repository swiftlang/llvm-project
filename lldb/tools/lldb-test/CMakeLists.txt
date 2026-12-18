get_property(LLDB_ALL_PLUGINS GLOBAL PROPERTY LLDB_PLUGINS)
# BEGIN SWIFT
# With LLDB_BUILD_SWIFT_PLUGIN_DYLIB, the Swift plugins are in
# liblldbPluginSwift, which needs liblldb. lldb-test links lldb statically, so
# it links the plugins themselves.
get_property(LLDB_SWIFT_DYLIB_PLUGINS GLOBAL PROPERTY LLDB_SWIFT_DYLIB_PLUGINS)
# END SWIFT

add_lldb_tool(lldb-test
  FormatUtil.cpp
  lldb-test.cpp
  SystemInitializerTest.cpp

  LINK_COMPONENTS
    Support
  LINK_LIBS
    lldbBreakpoint
    lldbCore
    lldbDataFormatters
    lldbExpression
    lldbHost
    lldbInitialization
    lldbInterpreter
    lldbSymbol
    lldbTarget
    lldbUtility
    lldbVersion
    ${LLDB_ALL_PLUGINS}
    # BEGIN SWIFT
    ${LLDB_SWIFT_DYLIB_PLUGINS}
    # END SWIFT
  )

# BEGIN Swift Mods
add_properties_for_swift_modules(lldb-test "../")
if (LLDB_BUILD_SWIFT_PLUGIN_DYLIB)
  target_compile_definitions(lldb-test PRIVATE LLDB_BUILD_SWIFT_PLUGIN_DYLIB)
endif()
# END Swift Mods

if(Python3_RPATH)
  set_property(TARGET lldb-test APPEND PROPERTY INSTALL_RPATH "${Python3_RPATH}")
  set_property(TARGET lldb-test APPEND PROPERTY BUILD_RPATH   "${Python3_RPATH}")
endif()

target_include_directories(lldb-test PRIVATE ${LLDB_SOURCE_DIR}/source)
target_include_directories(lldb-test PRIVATE ${LLDB_BINARY_DIR}/source)
