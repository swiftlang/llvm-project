"""
A type whose layout is dictated by an attribute such as @_alignment or
@_rawLayout is described by a builtin type descriptor, but its stored
properties are still visible.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftLayoutAttribute(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @swiftTest
    def test(self):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        self.expect(
            "frame variable around",
            substrs=["before = 1", "aligned = (x = 5)", "after = 2"],
        )
        self.expect("frame variable raw", substrs=["before = 3", "after = 4"])
        self.expect("frame variable mpe", substrs=["b = (obj = 0x"])
        # DWARF does not record the extra inhabitants of a struct, so without
        # reflection metadata the optional's layout cannot be computed.
        if self.isEmbeddedSwift():
            return
        # The extra inhabitants of the optional's payload come from a field
        # that is not the first one.
        self.expect("frame variable some", substrs=["x = 6", "obj = 0x"])
        self.expect("frame variable none", substrs=["nil"])
