import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftUnboundGenericPreviousExpression(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @requireNotEmbeddedSwift
    @swiftTest
    def test(self):
        """An expression never calls the wrapper of an earlier expression that
        was evaluated in a frame of the same generic type."""
        self.build()
        target, process, thread, _ = lldbutil.run_to_source_breakpoint(
            self, "break in touch", lldb.SBFileSpec("main.swift")
        )
        self.expect("expression --bind-generic-types false -- value", substrs=["42"])
        lldbutil.continue_to_source_breakpoint(
            self, process, "break in update", lldb.SBFileSpec("main.swift")
        )
        self.expect("expression value", substrs=["42"])
        self.expect("expression c", substrs=["1.5"])
