"""
DWARF and reflection metadata agree on how a class that follows the Objective-C
object model is reference counted. The DWARF records the object model with a
swift.ObjCClass annotation, and no reference to such a class, whether strong,
Optional, unowned or weak, is a native Swift reference.
"""

import lldb
import lldbsuite.test.lldbutil as lldbutil
from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftDWARFValidationObjCRefcounting(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @requireNotEmbeddedSwift
    @requireSwiftObjCInterop
    @swiftClangImporterTest
    def test(self):
        self.build()
        log = self.getBuildArtifact("types.log")
        self.runCmd("settings set testing.swift-validate-typesystem-dwarf report")
        self.runCmd('log enable -f "%s" lldb types' % log)
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        self.expect(
            "frame variable references",
            substrs=["strong = 0x", "x = 1", "y = 2", "t = 4", "z = 3"],
        )
        self.expect("frame variable -d run references.indirect", substrs=["y = 2"])
        self.runCmd("log disable lldb types")
        with open(log) as f:
            disagreements = [l for l in f if "disagree on the layout of" in l]
        self.assertEqual(disagreements, [])
