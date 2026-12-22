import lldb
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbtest as lldbtest
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftAsyncFnArgsDirect(lldbtest.TestBase):

    mydir = lldbtest.TestBase.compute_mydir(__file__)

    def check_args(self, frame):
        self.assertEqual(frame.FindVariable("n").GetValueAsSigned(), 7)
        box = frame.FindVariable("box")
        self.assertEqual(box.GetChildMemberWithName("value").GetValueAsSigned(), 42)
        big = frame.FindVariable("big")
        self.assertEqual(big.GetChildMemberWithName("c").GetValueAsSigned(), 3)

    @requireNotEmbeddedSwift
    @swiftTest
    @expectedFailureAll(debug_info=["pdb"])
    def test(self):
        """Test integer, class reference and indirect arguments of an async
        optimized function, read before and after a suspension point"""
        self.build()
        src = lldb.SBFileSpec('main.swift')

        # Before the suspension point, in the ramp function.
        target, process, thread, bkpt = lldbutil.run_to_source_breakpoint(
            self, 'Set ramp breakpoint here', src)
        self.check_args(thread.selected_frame)

        # After the suspension point, in a resume function.
        target.DeleteAllBreakpoints()
        lldbutil.run_break_set_by_source_regexp(self, 'Set breakpoint here')
        process.Continue()
        self.check_args(process.selected_thread.selected_frame)
