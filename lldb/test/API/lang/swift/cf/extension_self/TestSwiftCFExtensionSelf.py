"""
Test expression evaluation in an extension method of a Core Foundation type.

CF types such as CVPixelBuffer are imported by the Swift compiler as classes,
even though their clang type is a pointer to an opaque struct. Expressions in
their methods must therefore not be wrapped in a `mutating` function.
"""

import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestCase(TestBase):
    def run_to_breakpoint(self):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        # Swift type validation fails in IsPossibleDynamicType rdar://109611675
        self.runCmd("settings set symbols.swift-validate-typesystem false")

    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    @requireObjCFoundation
    def test(self):
        self.run_to_breakpoint()
        self.expect("expression self", substrs=["$R0 = 0x"])

    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    @requireObjCFoundation
    @skipIf(swift_module_importer="noclang")
    def test_type_in_expression(self):
        self.run_to_breakpoint()
        self.expect(
            "expression -- let local: CVPixelBuffer = self; local",
            substrs=["= 0x"],
        )
