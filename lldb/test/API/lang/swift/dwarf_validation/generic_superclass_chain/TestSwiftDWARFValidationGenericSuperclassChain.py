"""
DWARF and reflection metadata agree on the layout of a class whose superclass
is a specialization of a generic class that itself has a superclass.
"""

import lldb
import lldbsuite.test.lldbutil as lldbutil
from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftDWARFValidationGenericSuperclassChain(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @skipIfWindows
    @swiftTest
    @requireNotEmbeddedSwift
    def test(self):
        self.build()
        log = self.getBuildArtifact("types.log")
        self.runCmd("settings set testing.swift-validate-typesystem-dwarf report")
        self.runCmd('log enable -f "%s" lldb types' % log)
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
        self.runCmd("log disable lldb types")
        self.filecheck_log(log, __file__)
        # CHECK-NOT: disagree on the layout of
