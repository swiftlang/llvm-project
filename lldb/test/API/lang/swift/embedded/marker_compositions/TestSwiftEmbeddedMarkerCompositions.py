"""
Marker protocols don't exist at runtime, so an existential composed of them has
the layout of the same existential without them: one that loses a
class-constrained marker protocol stays class-constrained, and one left with
just a superclass is that class. Embedded Swift has no reflection metadata, so
LLDB works these types out from DWARF alone and has to leave the marker
protocols out itself.
"""

import lldb
import lldbsuite.test.lldbutil as lldbutil
from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftEmbeddedMarkerCompositions(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @skipUnlessDarwin
    @swiftTest
    @skipUnlessEmbeddedSwift
    def test(self):
        self.build()
        self.runCmd("setting set symbols.swift-enable-ast-context false")
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        self.expect("frame variable twoMarkers", substrs=["a.S", "x = 1"])
        for name in ["classBound", "classBoundMarker", "superclassAndMarker"]:
            self.expect(
                "frame variable " + name,
                substrs=["a.C", "b = 5", "y = 2"],
            )
        self.expect("frame variable markerAndProtocol", substrs=["a.S", "x = 1"])
        self.expect(
            "frame variable fields",
            substrs=[
                "twoMarkers = ",
                "x = 1",
                "classBound = 0x",
                "y = 2",
                "classBoundMarker = 0x",
                "y = 2",
                "superclassAndMarker = 0x",
                "y = 2",
                "markerAndProtocol = ",
                "x = 1",
            ],
        )
