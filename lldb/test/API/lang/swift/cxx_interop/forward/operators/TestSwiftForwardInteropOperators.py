"""
Test C++ operators, subscripts, and operator* in Swift expressions, and
stepping into them from Swift.
"""
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *


def cxx(*children):
    """The children of a C++ value, which LLDB shows under a synthetic
    Clang_Type child."""
    return [ValueCheck(name="Clang_Type", children=list(children))]


class TestSwiftForwardInteropOperators(TestBase):
    def launch(self, marker="break here"):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, marker, lldb.SBFileSpec("main.swift")
        )

    def continue_to(self, marker):
        lldbutil.continue_to_source_breakpoint(
            self, self.process(), marker, lldb.SBFileSpec("main.swift")
        )

    def check_step_in(self, function):
        """Step in and check that this stops in the C++ function."""
        self.thread().StepInto()
        frame = self.frame()
        self.assertIn(function, frame.GetFunctionName())
        self.assertEqual(
            frame.GetLineEntry().GetFileSpec().GetFilename(), "operators.h"
        )
        self.thread().StepOut()

    @swiftClangImporterTest
    @expectedFailureAll(debug_info=["pdb"])
    def test_frame_variable(self):
        self.launch()
        self.expect_var_path(
            "a", type="IntWrapper", children=cxx(ValueCheck(name="value", value="7"))
        )
        self.expect_var_path(
            "array",
            children=cxx(
                ValueCheck(
                    name="values",
                    children=[
                        ValueCheck(value="1"),
                        ValueCheck(value="2"),
                        ValueCheck(value="3"),
                    ],
                )
            ),
        )
        self.expect_var_path("box", children=cxx(ValueCheck(name="x", value="4")))
        self.expect_var_path(
            "addressOnly", children=cxx(ValueCheck(name="value", value="20"))
        )

    # Without ClangImporter, expressions can't see the C++ declarations
    # (rdar://106871275).
    @skipIf(swift_module_importer=["noclang"], bugnumber="rdar://106871275")
    @swiftClangImporterTest
    @expectedFailureAll(debug_info=["pdb"])
    def test_expr(self):
        self.launch()
        # Member, non-member, and friend operators.
        self.expect_expr("(a - b).value", result_value="4")
        self.expect_expr("(a + b).value", result_value="10")
        self.expect_expr("(-a).value", result_value="-7")
        self.expect_expr("a == b", result_summary="false")
        self.expect_expr("a == IntWrapper(value: 7)", result_summary="true")
        self.expect_expr("a < b", result_summary="false")
        # operator() and operator++.
        self.expect_expr("a()", result_value="7")
        self.expect_expr("a(5)", result_value="12")
        self.expect_expr("a.successor().value", result_value="8")
        self.expect_expr("a.value", result_value="7")
        # operator[] and operator*.
        self.expect_expr("array[1]", result_value="2")
        self.expect_expr("readOnly[2]", result_value="12")
        self.expect_expr("box.pointee", result_value="4")
        # A type with a non-trivial copy constructor is passed indirectly.
        self.expect_expr(
            "(addressOnly - AddressOnlyIntWrapper(5)).value", result_value="15"
        )
        self.expect_expr("addressOnly(1)", result_value="21")

        # Assign through the mutable operator[] and operator*, and call a
        # mutating operator.
        self.expect("expr array[1] = 20")
        self.expect_expr("array[1]", result_value="20")
        self.expect("expr box.pointee = 5")
        self.expect_expr("box.pointee", result_value="5")
        self.expect("expr a += b")
        self.expect_expr("a.value", result_value="10")

    @swiftClangImporterTest
    def test_step_in(self):
        self.launch("step into plus")
        self.check_step_in("operator+")
        self.continue_to("step into equals")
        self.check_step_in("operator==")
        self.continue_to("step into call")
        self.check_step_in("IntWrapper::operator()")
        # The subscript getter and the pointee property use the const
        # overloads.
        self.continue_to("step into subscript")
        self.check_step_in("Array3::operator[]")
        self.continue_to("step into pointee")
        self.check_step_in("Box::operator*")

    @swiftClangImporterTest
    def test_known_failures(self):
        self.launch("step into minus")

        if False:  # rdar://195486051
            # Swift calls C++ member operators through a compiler-generated
            # thunk such as static IntWrapper.- infix. Step-in steps out of the
            # thunk instead of through it, and stops at the next line.
            self.check_step_in("IntWrapper::operator-")
            self.continue_to("step into compound")
            self.check_step_in("IntWrapper::operator+=")
