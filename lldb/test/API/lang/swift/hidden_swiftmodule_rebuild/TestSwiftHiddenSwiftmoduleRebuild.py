"""
Test that HIDE_SWIFTMODULE keeps the main module's .swiftmodule away from the
debugger across incremental rebuilds of a shared test build directory.
"""

import os

from lldbsuite.test.decorators import *
from lldbsuite.test.lldbtest import *


class TestSwiftHiddenSwiftmoduleRebuild(TestBase):
    NO_DEBUG_INFO_TESTCASE = True

    @swiftTest
    def test(self):
        self.build()
        swiftmodule = self.getBuildArtifact("a.swiftmodule")
        self.assertFalse(
            os.path.exists(swiftmodule), "HIDE_SWIFTMODULE left a .swiftmodule"
        )

        # Make the object out of date without changing what it would be
        # compiled to, as a rebuilt compiler or a touched source would. The
        # frontend then leaves the object file alone, but the compile step
        # still writes the .swiftmodule anew.
        source_mtime = os.path.getmtime(self.getSourcePath("main.swift"))
        stale = source_mtime - 24 * 60 * 60
        os.utime(self.getBuildArtifact("main.swift.o"), (stale, stale))
        # make may compare timestamps at one-second resolution. Age the binary
        # so that an object written during the rebuild compares as newer.
        exe = self.getBuildArtifact("a.out")
        exe_mtime = os.path.getmtime(exe) - 2
        os.utime(exe, (exe_mtime, exe_mtime))

        self.build()
        self.assertFalse(
            os.path.exists(swiftmodule),
            "rebuild left a .swiftmodule despite HIDE_SWIFTMODULE",
        )
