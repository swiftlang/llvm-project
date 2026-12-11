add_lldb_unittest(SymbolFileNativePDBTests
  PdbAstBuilderTests.cpp
  PdbFPOProgramToDWARFExpressionTests.cpp
  UdtRecordCompleterTests.cpp

  LINK_COMPONENTS
    Support
    DebugInfoPDB
  LINK_LIBS
    lldbCore
    lldbHost
    lldbSymbol
    lldbPluginSymbolFileNativePDB
    lldbUtilityHelpers
  )
