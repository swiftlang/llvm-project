"""
Test that expressions in an explicitly-built program can use declarations
from a cross-import overlay. LLDB does not search the file system for
cross-import overlays in explicit module builds and relies on the overlay
being recorded among the program's imports.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftExplicitModulesCrossImportOverlay(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @swiftClangImporterTest
    @requireNotEmbeddedSwift
    def test(self):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift"),
            extra_images=["_Lib_Other"]
        )
        self.expect_expr("overlayFunc(p)", result_value="102")
