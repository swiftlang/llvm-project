"""
The fields of every class in a hierarchy are part of a class instance's layout,
including those of a superclass that is a specialization of a generic class.
Embedded Swift emits no reflection metadata, so the layout comes from DWARF.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftEmbeddedGenericSuperclassChain(TestBase):

    @swiftTest
    @skipUnlessEmbeddedSwift
    def test(self):
        self.build()
        self.runCmd("setting set symbols.swift-enable-ast-context false")
        _, _, thread, _ = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        leaf = thread.frames[0].FindVariable("leaf")
        middle = leaf.GetChildAtIndex(0)
        base = middle.GetChildAtIndex(0)
        lldbutil.check_variable(self, base.GetChildMemberWithName("a"), value="1")
        t = middle.GetChildMemberWithName("t")
        lldbutil.check_variable(self, t.GetChildMemberWithName("x"), value="7")
        lldbutil.check_variable(self, leaf.GetChildMemberWithName("b"), value="2")
