"""
Test C++ class and function template specializations.

Swift names a class template specialization after the Swift types of its
template arguments (MagicWrapper<CInt>), while the C++ debug info uses the C++
spelling (MagicWrapper<int>). Swift code can only name such a specialization
through a typedef.
"""
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *


def cxx(*fields):
    """The children of a C++ value, whose fields LLDB shows under a synthetic
    Clang_Type child."""
    return [ValueCheck(name="Clang_Type", children=list(fields))]


def field(name, value=None, children=None, dereference=None):
    return ValueCheck(
        name=name, value=value, children=children, dereference=dereference
    )


class TestSwiftForwardInteropTemplateSpecializations(TestBase):
    def launch(self):
        self.build()
        lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )

    def var(self, path):
        value = self.frame().GetValueForVariablePath(path)
        self.assertSuccess(value.GetError(), path)
        return value.GetValueAsSigned()

    def check_var(self, path, expected):
        self.assertEqual(self.var(path), expected, path)

    def holder_children(self):
        return [
            field("wrapped", children=cxx(field("t", "47"))),
            field("double", children=cxx(field("m", children=[field("t", "48")]))),
            field("number", "50"),
        ]

    def continue_to(self, breakpoint_text):
        lldbutil.continue_to_source_breakpoint(
            self, self.process(), breakpoint_text, lldb.SBFileSpec("main.swift")
        )

    @swiftClangImporterTest
    @expectedFailureAll(debug_info=["pdb"])
    def test_working(self):
        self.launch()
        self.expect_var_path(
            "wrappedInt", type="WrappedMagicInt", children=cxx(field("t", "42"))
        )
        self.expect_var_path("wrappedLong", children=cxx(field("t", "43")))
        # 44 is ','.
        self.expect_var_path("wrappedUChar", children=cxx(field("t", "','")))
        self.expect_var_path(
            "wrappedPtr",
            children=cxx(field("t", dereference=ValueCheck(value="7"))),
        )
        self.expect_var_path(
            "doubleWrapped", children=cxx(field("m", children=[field("t", "45")]))
        )
        self.expect_var_path(
            "triple",
            children=cxx(
                field(
                    "t",
                    children=[
                        ValueCheck(value="1"),
                        ValueCheck(value="2"),
                        ValueCheck(value="3"),
                    ],
                )
            ),
        )
        self.expect_var_path(
            "specialized",
            children=cxx(
                field("t", children=[field("value", "46")]),
                field("specialized", "1"),
            ),
        )
        # Swift and C++ spell this specialization the same way, so its
        # members can be looked up by name.
        self.check_var("specialized.t.value", 46)
        self.check_var("specialized.specialized", 1)
        self.check_var("holder.number", 50)
        # Embedded Swift reads the field types from DWARF, which keeps the
        # typedefs.
        if self.isEmbeddedSwift():
            self.expect_var_path("holder", children=self.holder_children())

        self.expect_expr(
            "wrappedInt",
            result_type="WrappedMagicInt",
            result_children=cxx(field("t", "42")),
        )
        self.expect_expr("wrappedInt.t", result_value="42")
        self.expect_expr("wrappedLong.t", result_value="43")
        self.expect_expr("wrappedUChar.t", result_value="44")
        self.expect_expr("wrappedPtr.t!.pointee", result_value="7")
        self.expect_expr("doubleWrapped.m.t", result_value="45")
        self.expect_expr("triple.t.1", result_value="2")
        self.expect_expr("specialized.specialized", result_value="1")

    # Without ClangImporter, expressions can't see the C++ declarations
    # (rdar://106871275).
    @skipIf(swift_module_importer=["noclang"], bugnumber="rdar://106871275")
    @swiftClangImporterTest
    @expectedFailureAll(debug_info=["pdb"])
    def test_not_working_in_noclang(self):
        self.launch()
        self.expect_expr("wrappedInt.getValuePlusArg(1)", result_value="43")
        self.expect_expr("doubleWrapped.getValuePlusArg(2)", result_value="47")
        self.expect_expr("specialized.getValuePlusArg(3)", result_value="50")
        self.expect_expr("holder.wrapped.t", result_value="47")
        self.expect_expr("holder.double.m.t", result_value="48")
        self.expect_expr("WrappedMagicInt(t: 99).t", result_value="99")
        self.expect("expr let $w = WrappedMagicLong(t: 100)")
        self.expect_expr("$w.t", result_value="100")
        # The program doesn't instantiate these.
        self.expect_expr("twice(CLong(6))", result_value="12")
        self.expect_expr("twice(2.5)", result_value="5")
        if not self.isEmbeddedSwift():
            self.expect_expr("twice(CInt(6))", result_value="12")

    @swiftClangImporterTest
    def test_known_failures(self):
        self.launch()

        if False:  # rdar://177432938
            # LLDB looks up MagicWrapper<CInt> in the C++ debug info, which
            # calls it MagicWrapper<int>. Looking up a member goes through the
            # Swift name, and reflection metadata names field types without
            # the typedef.
            self.check_var("wrappedInt.t", 42)
            self.check_var("*wrappedPtr.t", 7)
            self.check_var("doubleWrapped.m.t", 45)
            self.check_var("triple.t[1]", 2)
            if not self.isEmbeddedSwift():
                self.expect_var_path("holder", children=self.holder_children())

        if False:  # rdar://195384188
            # Optional's UnsafeCxxInputIterator conformance from the Cxx
            # module isn't in the target. Embedded Swift asserts in IRGen.
            self.expect_expr("wrappedPtr.t.pointee", result_value="7")

        if False:  # rdar://195383961
            # Embedded Swift can't deserialize the program's own reference to
            # twice<CInt>.
            if self.isEmbeddedSwift():
                self.expect_expr("twice(CInt(6))", result_value="12")

        if False:  # rdar://177432938
            self.continue_to("break in generic")
            t = self.frame().FindVariable("t", lldb.eDynamicCanRunTarget)
            ValueCheck(children=cxx(field("t", "42"))).check_value(self, t)
            self.expect_expr("t.t", result_value="42")

        if False:  # rdar://195383951
            # The module's debug info only declares MagicWrapper<short>, and
            # the Swift debug info describes it only by its Swift name and
            # size. Every expression in this frame fails to materialize
            # wrappedShort.
            self.continue_to("break in onlySwiftInstantiates")
            self.expect_var_path("wrappedShort", children=cxx(field("t", "49")))
            self.expect_expr("wrappedShort.t", result_value="49")
