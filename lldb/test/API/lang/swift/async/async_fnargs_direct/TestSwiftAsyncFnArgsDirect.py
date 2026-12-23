import lldb
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbtest as lldbtest
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftAsyncFnArgsDirect(lldbtest.TestBase):

    mydir = lldbtest.TestBase.compute_mydir(__file__)

    def check_args(self, thread):
        # Check the first non-inlined frame.
        frame = next(f for f in thread.frames if not f.IsInlined())
        n = frame.FindVariable("n")
        self.assertTrue(n.IsValid(), f"no 'n' in {frame}")
        self.assertEqual(n.GetValueAsSigned(), 7, f"{n} in {frame}")
        box = frame.FindVariable("box")
        self.assertEqual(
            box.GetChildMemberWithName("value").GetValueAsSigned(), 42, str(box))
        big = frame.FindVariable("big")
        self.assertEqual(
            big.GetChildMemberWithName("c").GetValueAsSigned(), 3, str(big))

    @requireNotEmbeddedSwift
    @swiftTest
    @expectedFailureAll(debug_info=["pdb"])
    # On Win64 the async context is spilled to a slot that is not directly
    # below the saved frame pointer, where LLDB looks for it.
    @expectedFailureAll(oslist=["windows"])
    def test(self):
        """Test integer, class reference and indirect arguments of an async
        optimized function, read before and after a suspension point"""
        self.build()
        src = lldb.SBFileSpec('main.swift')

        # Before the suspension point, in the ramp function.
        target, process, thread, bkpt = lldbutil.run_to_source_breakpoint(
            self, 'Set ramp breakpoint here', src)
        self.check_args(thread)

        # After the suspension point, in a resume function.
        target.DeleteAllBreakpoints()
        bkpt = target.BreakpointCreateBySourceRegex('Set breakpoint here', src)
        self.assertGreater(bkpt.GetNumLocations(), 0)
        threads = lldbutil.continue_to_breakpoint(process, bkpt)
        self.assertEqual(len(threads), 1)
        self.check_args(threads[0])
