"""
Test that inspecting the bridge object of a small string doesn't try to read
the metadata of a class instance.
"""
import lldb
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbtest as lldbtest
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftBridgeObjectDynamicType(lldbtest.TestBase):
    @swiftTest
    def test(self):
        self.build()
        log = self.getBuildArtifact("types.log")
        self.runCmd("log enable -f %s lldb types" % log)
        (_, _, thread, _) = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        frame = thread.GetFrameAtIndex(0)
        var = frame.GetValueForVariablePath(
            "s._guts._object._object", lldb.eDynamicCanRunTarget
        )
        lldbutil.check_variable(self, var, typename="Builtin.BridgeObject")
        with open(log) as f:
            self.assertNotIn("could not read typeref for type: $sBbD", f.read())
