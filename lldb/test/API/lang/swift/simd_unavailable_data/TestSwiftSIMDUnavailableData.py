import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftSIMDUnavailableData(TestBase):

    @requireNotEmbeddedSwift
    @swiftTest
    def test(self):
        """Test that the SIMD summary provider fails gracefully on a value
        whose contents are unavailable."""
        self.build()
        target, _, thread, _ = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift"))
        frame = thread.GetFrameAtIndex(0)

        for name, summary in [("v3", "(1, 2, 3)"), ("v4", "(1, 2, 3, 4)")]:
            var = frame.FindVariable(name)
            lldbutil.check_variable(self, var, summary=summary)

            empty = target.CreateValueFromData(name + "_empty", lldb.SBData(),
                                               var.GetType())
            self.assertTrue(empty.IsValid())
            self.assertIsNone(empty.GetSummary())
