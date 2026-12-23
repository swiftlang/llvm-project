"""
Test C++ standard library types in Swift expressions: the conversions,
subscripts, and Collection APIs that the CxxStdlib overlay adds.
"""
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *


def cxx(*children, summary=None):
    """The children of a C++ value, which LLDB shows under a synthetic
    Clang_Type child."""
    return [ValueCheck(name="Clang_Type", summary=summary, children=list(children) or None)]


def values(*vals):
    return [ValueCheck(value=v) for v in vals]


def pair(first, second):
    return ValueCheck(
        children=[
            ValueCheck(name="first", value=first),
            ValueCheck(name="second", value=second),
        ]
    )


class TestSwiftForwardInteropSTLExpressions(TestBase):
    def launch(self):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )

    @skipIfLinux  # rdar://106532498
    @skipIfWindows
    # Without ClangImporter, importing std::optional crashes
    # (rdar://106438227).
    @skipIf(swift_module_importer=["noclang"], bugnumber="rdar://106438227")
    @swiftClangImporterTest
    def test_frame_variable(self):
        self.launch()
        self.expect_var_path(
            "vector", type="VectorOfInt", children=cxx(*values("1", "2", "3"))
        )
        self.expect_var_path("map", children=cxx(pair("1", "10"), pair("2", "20")))
        self.expect_var_path("set", children=cxx(*values("4", "5", "6")))
        self.expect_var_path(
            "optional", children=cxx(ValueCheck(name="Value", value="7"))
        )
        self.expect_var_path(
            "pair",
            children=cxx(
                ValueCheck(name="first", value="8"),
                ValueCheck(name="second", value="9"),
            ),
        )
        self.expect_var_path(
            "uniquePtr",
            children=cxx(
                ValueCheck(name="pointer", dereference=ValueCheck(value="11"))
            ),
        )
        self.expect_var_path(
            "sharedPtr",
            children=cxx(
                ValueCheck(name="pointer", dereference=ValueCheck(value="12"))
            ),
        )
        self.expect_var_path("string", children=cxx(summary='"Hello"'))
        self.expect_var_path("stringView", children=cxx(summary='"View"'))
        self.expect_var_path("u16String", children=cxx(summary='u"Wide"'))

        lldbutil.continue_to_source_breakpoint(
            self, self.process(), "break in loop", lldb.SBFileSpec("main.swift")
        )
        self.expect_var_path("element", value="1")

    @skipIfLinux  # rdar://106532498
    @skipIfWindows
    @skipIf(swift_module_importer=["noclang"], bugnumber="rdar://106438227")
    # The libc++ in older SDKs declares more accessors, such as
    # optional::operator*, as returning member typealiases, which LLDB can't
    # resolve (rdar://177432938). The host version stands in for the SDK's.
    @skipIf(macos_version=["<", "27.0"], bugnumber="rdar://177432938")
    @swiftClangImporterTest
    def test_expr(self):
        self.launch()
        # Whether the result has a member typealias type depends on the libc++
        # version; see test_known_failures.
        self.expect_expr("vector[0] == 1", result_summary="true")
        self.expect_expr("map[1]! == 10", result_summary="true")
        self.expect_expr("map[3] == nil", result_summary="true")
        self.expect_expr("optional.pointee", result_value="7")
        self.expect_expr("optional.value! == 7", result_summary="true")
        self.expect_expr("pair.first", result_value="8")
        self.expect_expr("pair.second", result_value="9")
        self.expect_expr("uniquePtr.pointee", result_value="11")
        self.expect_expr("sharedPtr.pointee == 12", result_summary="true")
        self.expect_expr("function(4)", result_value="12")
        self.expect_expr("seconds.count() == 13", result_summary="true")
        if self.isEmbeddedSwift():
            # In Embedded Swift, the target lacks the synthesized Collection
            # conformances (rdar://195388309), some of these expressions
            # assert in IRGen (rdar://195388314), and the String and Duration
            # initializers aren't available.
            return

        self.expect_expr("vector.count", result_value="3")
        self.expect_expr("vector.contains(2)", result_summary="true")
        self.expect_expr("Array(vector)", result_children=values("1", "2", "3"))
        self.expect_expr(
            "vector.map { $0 * 2 }", result_children=values("2", "4", "6")
        )
        self.expect_expr("set.contains(5)", result_summary="true")
        self.expect_expr("Array(set).count", result_value="3")
        self.expect_expr("string.size() == 5", result_summary="true")
        self.expect_expr("String(string)", result_summary='"Hello"')
        self.expect_expr('String(std.string("abc"))', result_summary='"abc"')
        self.expect_expr("String(stringView)", result_summary='"View"')
        self.expect_expr("String(u16String)", result_summary='"Wide"')
        self.expect_expr("Duration(seconds) == .seconds(13)", result_summary="true")

    @skipIfLinux  # rdar://106532498
    @skipIfWindows
    @skipIf(swift_module_importer=["noclang"], bugnumber="rdar://106438227")
    @swiftClangImporterTest
    def test_known_failures(self):
        self.launch()

        if False:  # rdar://177432938
            # LLDB looks up C++ member typealiases such as size_type,
            # element_type, rep, Value, and Element through the Swift name of
            # the specialization (vector<CInt>), fails, and displays the
            # underlying Swift integer's _value field.
            self.expect_expr("map[1]!", result_value="10")
            self.expect_expr("optional.value!", result_value="7")
            self.expect_expr("string.size()", result_value="5")
            self.expect_expr("map.size()", result_value="2")
            # Only with a libc++ that declares vector::reference as
            # value_type&.
            self.expect_expr("vector[0]", result_value="1")
            if self.isEmbeddedSwift():
                self.expect_expr("vector.size()", result_value="3")
            else:
                self.expect_expr("sharedPtr.pointee", result_value="12")
                self.expect_expr("seconds.count()", result_value="13")
                self.expect_expr("Array(set)[0]", result_value="4")
                # Without a typedef to fall back on, a result can't be
                # displayed at all.
                self.expect_expr('std.string("abc")', result_summary='"abc"')

        if False:  # rdar://195388418
            # The element type can't be resolved (rdar://177432938), and the
            # Swift Array formatter asserts that it has a stride.
            if not self.isEmbeddedSwift():
                self.expect_expr("Array(set)", result_children=values("4", "5", "6"))

        if False:  # rdar://195388309
            # The expression needs the synthesized conformance of
            # std.vector<CInt> to Sequence, which the program doesn't contain.
            if self.isEmbeddedSwift():
                self.expect_expr("vector.count", result_value="3")
                self.expect_expr("vector.contains(2)", result_summary="true")

        if False:  # rdar://195388314
            # IRGen asserts while emitting prespecialized metadata for
            # ArraySlice<τ_0_0>.
            if self.isEmbeddedSwift():
                self.expect_expr("set.contains(5)", result_summary="true")
