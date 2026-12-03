"""
DWARF and reflection metadata agree on the layout of a type whose layout is
dictated by an attribute, and of a type that contains one.

The comparison only exists in an asserts-enabled LLDB; without one this test
compares nothing.
"""

import lldb
import lldbsuite.test.lldbutil as lldbutil
from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftDWARFValidationManualLayout(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @swiftTest
    @requireNotEmbeddedSwift
    def test(self):
        self.build()
        log = self.getBuildArtifact("types.log")
        self.runCmd("settings set testing.swift-validate-typesystem-dwarf report")
        self.runCmd('log enable -f "%s" lldb types' % log)
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        self.expect("frame variable around", substrs=["before = 1", "after = 2"])
        self.runCmd("log disable lldb types")
        with open(log) as f:
            disagreements = [l for l in f if "disagree on the layout of" in l]
        self.assertEqual(disagreements, [])
