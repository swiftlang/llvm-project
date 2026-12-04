"""
Some types have a layout that cannot be derived from their stored properties,
because it is dictated by an attribute such as @_alignment or @_rawLayout.
Embedded Swift emits no reflection metadata, so the layout of a type containing
one has to come from the size and alignment recorded in DWARF.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftEmbeddedLayoutAttribute(TestBase):
    def setup(self):
        self.build()
        self.runCmd("setting set symbols.swift-enable-ast-context false")
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )

    @skipUnlessDarwin
    @swiftTest
    @skipUnlessEmbeddedSwift
    def test_alignment(self):
        self.setup()
        self.expect(
            "frame variable around",
            substrs=["before = 1", "after = 2"],
        )

    @skipUnlessDarwin
    @swiftTest
    @skipUnlessEmbeddedSwift
    def test_raw_layout(self):
        self.setup()
        self.expect(
            "frame variable atomic", substrs=["before = 3", "after = 4"]
        )
