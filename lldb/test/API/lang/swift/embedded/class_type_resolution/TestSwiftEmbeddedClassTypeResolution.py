import lldb
from lldbsuite.test.lldbtest import *
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftEmbeddedClassTypeResolution(TestBase):
    SHARED_BUILD_TESTCASE = False

    def check_dynamic_types(self, dictionary=None):
        self.build(dictionary=dictionary)
        self.runCmd("setting set symbols.swift-enable-ast-context false")

        target, process, thread, _ = lldbutil.run_to_source_breakpoint(
            self, "break here", lldb.SBFileSpec("main.swift")
        )
        self.expect('frame variable s', substrs=['a.Sub', 'a.Super', 'superField = 42', 'subField = 100'])
        self.expect('frame variable p', substrs=['a.Sub', 'a.Super', 'superField = 42', 'subField = 100'])
        return target

    @skipUnlessDarwin
    @swiftTest
    @skipUnlessEmbeddedSwift
    def test(self):
        self.check_dynamic_types()

    @skipUnlessDarwin
    @swiftTest
    @skipUnlessEmbeddedSwift
    @skipUnlessArm64eSupported
    def test_arm64e(self):
        """arm64e signs the metadata pointer of a heap object."""
        target = self.check_dynamic_types({"ARCH": "arm64e"})
        self.assertTrue(target.GetTriple().startswith("arm64e-"), target.GetTriple())
