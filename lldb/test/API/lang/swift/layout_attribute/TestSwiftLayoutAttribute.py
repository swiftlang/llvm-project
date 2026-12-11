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
        frame = self.frame()

        def child(valobj, *names):
            for name in names:
                valobj = valobj.GetChildMemberWithName(name)
            return valobj

        around = frame.FindVariable("around")
        lldbutil.check_variable(self, child(around, "before"), value="1")
        lldbutil.check_variable(self, child(around, "aligned", "x"), value="5")
        lldbutil.check_variable(self, child(around, "after"), value="2")

        raw = frame.FindVariable("raw")
        lldbutil.check_variable(self, child(raw, "before"), value="3")
        lldbutil.check_variable(self, child(raw, "after"), value="4")

        mpe_obj = child(frame.FindVariable("mpe"), "b", "obj")
        self.assertTrue(mpe_obj.IsValid())
        self.assertTrue(mpe_obj.GetValue().startswith("0x"))

        # DWARF does not record the extra inhabitants of a struct, so without
        # reflection metadata the optional's layout cannot be computed.
        if self.isEmbeddedSwift():
            return
        # The extra inhabitants of the optional's payload come from a field
        # that is not the first one.
        some = frame.FindVariable("some")
        lldbutil.check_variable(self, child(some, "x"), value="6")
        self.assertTrue(child(some, "obj").GetValue().startswith("0x"))
        lldbutil.check_variable(self, frame.FindVariable("none"), summary="nil")
