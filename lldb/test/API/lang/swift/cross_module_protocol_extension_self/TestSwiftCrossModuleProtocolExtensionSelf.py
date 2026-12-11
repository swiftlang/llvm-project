"""
Test expressions in protocol extension methods whose `Self` is bound to a type
from a module that the frame's explicit-modules expression context can't see.
"""

from collections import defaultdict

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftCrossModuleProtocolExtensionSelf(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    def diagnostics(self, expr):
        """Return the diagnostic messages of a failing expression by severity."""
        error = self.frame().EvaluateExpression(expr).GetError()
        self.assertTrue(error.Fail(), expr)
        errors = error.GetErrorData().GetValueForKey("errors")
        diags = defaultdict(list)
        for detail in errors.GetItemAtIndex(0).GetValueForKey("details"):
            severity = str(detail.GetValueForKey("severity"))
            diags[severity].append(str(detail.GetValueForKey("message")))
        return diags

    def check_frame(self, local):
        """Expressions without `self` work; `self` itself fails with an
        explanation."""
        self.expect("expression -- local", substrs=[local])
        diags = self.diagnostics("self")
        for severity, prefix in [
            ("error", "cannot find 'self' in scope"),
            ("warning", "Couldn't realize Swift AST type of self."),
            ("note", "type for self cannot be reconstructed:"),
        ]:
            self.assertTrue(any(m.startswith(prefix) for m in diags[severity]), diags)

    @requireNotEmbeddedSwift
    @swiftTest
    @skipIf(debug_info=["pdb"])
    def test(self):
        self.build()
        log = self.getBuildArtifact("types.log")
        self.runCmd(f"log enable lldb types -f '{log}'")
        lib = lldb.SBFileSpec("Lib.swift")

        _, process, _, _ = lldbutil.run_to_source_breakpoint(
            self,
            "break in static method",
            lib,
            extra_images=["Lib"],
            has_locations_before_run=False,
        )
        self.expect("frame variable self", substrs=["a.Client.Type"])
        self.expect("expression -- 1 + 1", substrs=["2"])
        self.check_frame("42")

        lldbutil.continue_to_source_breakpoint(
            self, process, "break in instance method", lib
        )
        self.expect("frame variable self", substrs=["a.Client"])
        self.check_frame("23")

        # The closure captures `copy`, so the diagnostic must not claim otherwise.
        lldbutil.continue_to_source_breakpoint(self, process, "break in closure", lib)
        self.expect("frame variable copy", substrs=["a.Client"])
        self.check_frame("23")
        self.assertEqual(
            self.diagnostics("copy")["error"], ["cannot find 'copy' in scope"]
        )

        self.filecheck_log(log, __file__)
        # CHECK: SwiftASTContextForExpressions(module: "Lib", cu: "Lib.swift")::LogConfiguration() -- Explicit modules : true
