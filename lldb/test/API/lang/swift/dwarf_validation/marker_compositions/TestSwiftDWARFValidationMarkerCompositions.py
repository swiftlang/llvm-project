"""
DWARF and reflection metadata agree on the layout of existentials composed of
marker protocols. Marker protocols don't exist at runtime, so such an
existential has the layout of the same existential without them, which is how
reflection metadata names it: an existential that loses a class-constrained
marker protocol stays class-constrained, and one left with just a superclass is
that class. LLDB has to leave them out of every type it lowers, including the
field types it reads from DWARF, whichever debug info it has parsed so far.

The comparison only exists in an asserts-enabled LLDB; without one this test
only checks that the values print.
"""

import lldb
import lldbsuite.test.lldbutil as lldbutil
from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftDWARFValidationMarkerCompositions(TestBase):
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
        self.expect("frame variable twoMarkers", substrs=["(a.S) twoMarkers = (x = 1)"])
        self.expect(
            "frame variable threeMarkers", substrs=["(a.S) threeMarkers = (x = 1)"]
        )
        for name in [
            "classBound",
            "classBoundMarker",
            "classBoundMarkerAndProtocol",
            "superclassAndMarker",
        ]:
            self.expect(
                "frame variable " + name,
                substrs=["(a.C) %s = 0x" % name, "b = 5", "y = 2"],
            )
        # The payload of the Optional isn't checked, because LLDB shows an
        # Optional of an existential field as its existential container.
        self.expect(
            "frame variable fields",
            substrs=[
                "twoMarkers = (x = 1)",
                "threeMarkers = (x = 1)",
                "classBound = 0x",
                "y = 2",
                "classBoundTwo = 0x",
                "y = 2",
                "optional = ",
                "classBoundMarker = 0x",
                "y = 2",
                "classBoundMarkerAndClassBound = 0x",
                "y = 2",
                "superclassAndMarker = 0x",
                "y = 2",
                "markerAndProtocol = (x = 1)",
                "sendable = (x = 1)",
                "sendableAndProtocol = (x = 1)",
                "payload = markers",
                "markers = (x = 1)",
                "function = ",
                "metatype = ",
            ],
        )
        self.expect("frame variable box", substrs=["payload = (x = 1)", "tag = 3"])
        self.runCmd("log disable lldb types")
        with open(log) as f:
            contents = f.read()
        disagreements = [
            l for l in contents.splitlines() if "disagree on the layout of" in l
        ]
        self.assertEqual(disagreements, [])
        self.assertNotIn("no field descriptor", contents)
