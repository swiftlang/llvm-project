"""
Test that the bridge object of a small string isn't resolved as an ObjC tagged
pointer, whichever tagged pointer class its bits happen to select.
"""
import lldb
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbtest as lldbtest
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftBridgeObjectTaggedClasses(lldbtest.TestBase):
    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    # This test depends on Foundation's tagged pointer classes.
    @requireObjCFoundation
    def test(self):
        self.build()
        # On the bots only, Swift typesystem validation fails.
        self.runCmd("settings set symbols.swift-validate-typesystem false")
        (_, _, thread, _) = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        frame = thread.GetFrameAtIndex(0)
        for i in range(8):
            var = frame.GetValueForVariablePath(
                "s%d._guts._object._object" % i, lldb.eDynamicCanRunTarget
            )
            lldbutil.check_variable(self, var, typename="Builtin.BridgeObject")
