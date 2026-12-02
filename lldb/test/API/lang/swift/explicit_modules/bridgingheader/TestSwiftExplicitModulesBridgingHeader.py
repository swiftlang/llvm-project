import os
import shutil

import lldb
from lldbsuite.test.decorators import *
import lldbsuite.test.lldbtest as lldbtest
import lldbsuite.test.lldbutil as lldbutil


class TestSwiftExplicitModules(lldbtest.TestBase):
    NO_DEBUG_INFO_TESTCASE = True
    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    @skipIf(setting=('symbols.use-swift-clangimporter', 'false'), bugnumber='rdar://157258485')
    def test_with_deleted_header(self):
        """Test explicit Swift modules with bridging headers"""
        self.build()
        secret = self.getBuildArtifact("secret")
        import shutil
        shutil.rmtree(secret)

        target, process, thread, bkpt = lldbutil.run_to_source_breakpoint(
            self, 'Set breakpoint here', lldb.SBFileSpec('main.swift'))
        log = self.getBuildArtifact("types.log")
        self.expect('log enable lldb types -f "%s"' % log)
        self.runCmd('settings set symbols.swift-validate-typesystem false')
        self.expect("frame variable s", substrs=['i = 23'])
        self.expect("frame variable m", substrs=['j = 42'])
        # FIXME: Can this be avoided?
        self.expect("expression s", error=True,
                    substrs=["could not find file", "referenced by AST file", ".pch"])
        self.expect("expression m", error=True,
                    substrs=["could not find file", "referenced by AST file", ".pch"])
        self.filecheck_log(log, __file__)
        # CHECK: LogConfiguration
        # CHECK-NOT: secret
        # CHECK: Import 

    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    @skipIf(setting=('symbols.use-swift-clangimporter', 'false'), bugnumber='rdar://157258485')
    def test(self):
        """Test explicit Swift modules with bridging headers"""
        self.build()
        target, process, thread, bkpt = lldbutil.run_to_source_breakpoint(
            self, 'Set breakpoint here', lldb.SBFileSpec('main.swift'))
        self.runCmd('settings set symbols.swift-validate-typesystem false')
        self.expect("frame variable s", substrs=['i = 23'])
        self.expect("frame variable m", substrs=['j = 42'])
        self.expect("expression s", substrs=['i = 23'])
        self.expect("expression m", substrs=['j = 42'])

    @requireNotEmbeddedSwift
    @swiftClangImporterTest
    @skipIf(setting=('symbols.use-swift-clangimporter', 'false'), bugnumber='rdar://157258485')
    def test_no_implicit_module_builds(self):
        """Test that loading the bridging PCH and evaluating expressions
           in an explicitly-built project doesn't implicitly build any
           Clang or Swift modules."""
        self.build()
        mod_cache = self.getBuildArtifact("implicit-module-cache")
        if os.path.isdir(mod_cache):
            shutil.rmtree(mod_cache)
        self.runCmd('settings set symbols.clang-modules-cache-path "%s"'
                    % mod_cache)
        log = self.getBuildArtifact("types.log")
        self.expect('log enable lldb types -f "%s"' % log)
        self.runCmd('settings set symbols.swift-validate-typesystem false')
        lldbutil.run_to_source_breakpoint(
            self, 'Set breakpoint here', lldb.SBFileSpec('main.swift'))
        self.expect("expression s", substrs=['i = 23'])
        self.expect("expression m", substrs=['j = 42'])

        # Make sure the bridging header was imported as a PCH while
        # creating the ClangImporter, which is the path under test.
        self.filecheck_log(log, __file__, "--check-prefix=CHECK-PCH")
        # CHECK-PCH: Found bridging PCH {{.*}}.pch
        # CHECK-PCH: Using Clang module cache path: {{.*}}implicit-module-cache

        built = []
        for root, _, files in os.walk(mod_cache):
            built += [os.path.join(root, f) for f in files
                      if f.endswith((".pcm", ".swiftmodule"))]
        self.assertEqual(built, [], "implicitly built modules")
