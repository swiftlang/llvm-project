"""
Test the diagnostics for expressions that refer to 'self', or to a member of
'self', from a closure that did not capture 'self'.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil

NOT_CAPTURED = "not captured"


class TestSwiftExprClosureSelfNotCaptured(TestBase):
    def continue_to(self, process, pattern):
        threads = lldbutil.continue_to_source_breakpoint(
            self, process, pattern, lldb.SBFileSpec("main.swift")
        )
        self.assertEqual(len(threads), 1)
        return threads[0]

    def parent_frame(self, thread, parent):
        for frame in thread.frames:
            if frame.GetDisplayFunctionName() == parent:
                return frame
        self.fail(f"no frame for '{parent}'")

    def check_uncaptured_member(self, thread, parent, member, **expected):
        member_of_self = f"'{member}' is a member of 'self' in function '{parent}'"
        for cmd in ["expression", "frame variable"]:
            self.expect(
                f"{cmd} {member}", error=True, substrs=[member_of_self, NOT_CAPTURED]
            )
        # As the hint says, 'self' is available in the parent frame.
        lldbutil.check_variable(
            self,
            self.parent_frame(thread, parent).GetValueForVariablePath(f"self.{member}"),
            **expected,
        )

    @requireNotEmbeddedSwift
    @swiftTest
    def test(self):
        self.build()
        _, process, thread, _ = lldbutil.run_to_source_breakpoint(
            self, "break in class closure", lldb.SBFileSpec("main.swift")
        )
        parent = "Step.execute(completion:)"
        for cmd, var in [
            ("frame variable self", "self"),
            ("expression local", "local"),
            ("expression self", "self"),
            ("expression self.url", "self"),
        ]:
            self.expect(
                cmd,
                error=True,
                substrs=[f"'{var}' existed in function '{parent}'", NOT_CAPTURED],
            )
        lldbutil.check_variable(
            self, self.parent_frame(thread, parent).FindVariable("local"), value="23"
        )
        self.check_uncaptured_member(thread, parent, "url", value="42")
        # A name that is neither a local nor a member of the parent's 'self'
        # gets no hint.
        self.expect(
            "expression urll",
            error=True,
            matching=False,
            substrs=[NOT_CAPTURED],
        )

        thread = self.continue_to(process, "break in capturing closure")
        self.expect_expr("url", result_type="Int", result_value="42")
        self.expect_expr("self.url", result_type="Int", result_value="42")
        lldbutil.check_variable(
            self, thread.frames[0].GetValueForVariablePath("url"), value="42"
        )

        thread = self.continue_to(process, "break in struct closure")
        self.check_uncaptured_member(
            thread, "StructStep.execute(completion:)", "url", value="43"
        )

        thread = self.continue_to(process, "break in generic closure")
        parent = "GenericStep.execute(completion:)"
        self.check_uncaptured_member(thread, parent, "url", value="44")
        self.check_uncaptured_member(thread, parent, "payload", summary='"payload"')

        # FIXME: The closure has no metadata for the generic parameters, so
        # they are bound to a placeholder that does not satisfy their
        # requirements. Fields of associated types cannot be laid out, and no
        # member is found (rdar://154306043).
        self.continue_to(process, "break in constrained closure")
        self.expect(
            "expression url", error=True, matching=False, substrs=[NOT_CAPTURED]
        )

        # A closure that uses the generic parameters has their metadata.
        thread = self.continue_to(process, "break in closure using C")
        parent = "ConstrainedStep.executeUsingC(completion:)"
        self.check_uncaptured_member(thread, parent, "url", value="45")
        self.check_uncaptured_member(thread, parent, "first", value="1")
