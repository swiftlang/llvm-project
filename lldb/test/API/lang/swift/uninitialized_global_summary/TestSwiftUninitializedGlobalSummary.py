"""
Test that an uninitialized Swift class reference is reported as <uninitialized>
consistently by the CLI and the SB API.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestCase(TestBase):
    @requireNotEmbeddedSwift
    @swiftTest
    def test(self):
        self.build()
        target, _, _, _ = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )

        self.expect("target variable g", substrs=["g = <uninitialized>"])

        g = target.FindFirstGlobalVariable("g")
        self.assertTrue(g.IsValid())
        self.assertEqual(g.GetSummary(), "<uninitialized>")

        stream = lldb.SBStream()
        g.GetDescription(stream)
        self.assertIn("<uninitialized>", stream.GetData())
