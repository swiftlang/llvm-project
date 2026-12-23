# -*- Python -*-

import json
import os
import platform
import re
import shutil
import site
import subprocess
import sys

import lit.formats
from lit.llvm import llvm_config
from lit.llvm.subst import FindTool
from lit.llvm.subst import ToolSubst

sys.path.append(os.path.join(config.lldb_src_root, "test"))
site.addsitedir(os.path.dirname(__file__))
from helper import toolchain

import lldbprewarm

lldbprewarm.prewarm(lit_config, config)

# name: The name of this test suite.
config.name = "lldb-shell"

config.test_format = toolchain.ShTestLldb()

# suffixes: A list of file extensions to treat as test files. This is overriden
# by individual lit.local.cfg files in the test subdirectories.
config.suffixes = [".test", ".cpp", ".s", ".m", ".ll", ".c"]

# excludes: A list of directories to exclude from the testsuite. The 'Inputs'
# subdirectories contain auxiliary inputs for various tests in their parent
# directories.
config.excludes = ["Inputs", "CMakeLists.txt", "README.txt", "LICENSE.txt"]

# test_source_root: The root path where tests are located.
config.test_source_root = os.path.dirname(__file__)

# test_exec_root: The root path where tests should be run.
config.test_exec_root = os.path.join(config.lldb_obj_root, "test", "Shell")

# Propagate environment vars.
llvm_config.with_system_environment(
    [
        "FREEBSD_LEGACY_PLUGIN",
        "HOME",
        "TEMP",
        "TMP",
        "XDG_CACHE_HOME",
    ]
)

# Enable sanitizer runtime flags.
if config.llvm_use_sanitizer:
    config.environment["ASAN_OPTIONS"] = "detect_stack_use_after_return=1"
    # Begin Swift mod.
    # Swift's libReflection builds without ASAN, which causes a known
    # false positive in std::vector. We also want to support testing a sanitized
    # lldb using unsanitized llvm, clang, and swift libraries.
    config.environment["ASAN_OPTIONS"] += ":detect_container_overflow=0"
    # FIXME: This is the wrong place to disable this. This is working
    # around the fact that the ci.swift.org scripts build only LLDB with
    # asan and this creates an ODR violation in Allocator.h that breaks
    # poisoning.
    config.environment["ASAN_OPTIONS"] += ":allow_user_poisoning=0"
    # End Swift mod.
    tsan_suppressions = os.path.join(
        os.path.dirname(config.test_source_root), "tsan-suppressions.txt"
    )
    tsan_options = "halt_on_error=1:suppressions=" + tsan_suppressions
    if config.lldb_test_extra_tsan_options:
        tsan_options += ":" + config.lldb_test_extra_tsan_options
    config.environment["TSAN_OPTIONS"] = tsan_options
    config.environment["MallocNanoZone"] = "0"

if config.lldb_platform_url and config.cmake_sysroot and config.enable_remote:
    if re.match(r".*-linux.*", config.target_triple):
        config.available_features.add("remote-linux")
else:
    # After this, enable_remote == True iff remote testing is going to be used.
    config.enable_remote = False

llvm_config.use_default_substitutions()
toolchain.use_lldb_substitutions(config)
toolchain.use_support_substitutions(config)

if re.match(r"^arm(hf.*-linux)|(.*-linux-gnuabihf)", config.target_triple):
    config.available_features.add("armhf-linux")

if re.match(r".*-(windows|mingw32)", config.target_triple):
    config.available_features.add("target-windows")

if re.match(r".*-(windows-msvc)$", config.target_triple):
    config.available_features.add("windows-msvc")

if re.match(r".*-(windows-gnu|mingw32)$", config.target_triple):
    config.available_features.add("windows-gnu")

if config.targets_to_build:
    for arch in config.targets_to_build.split(";"):
        if arch:
            config.available_features.add(arch.lower() + "-registered-target")


def calculate_arch_features(arch_string):
    # This will add a feature such as x86, arm, mips, etc for each built
    # target
    features = []
    for arch in arch_string.split():
        features.append(arch.lower())
    return features


# Run llvm-config and add automatically add features for whether we have
# assertions enabled, whether we are in debug mode, and what targets we
# are built for.
llvm_config.feature_config(
    [
        ("--assertion-mode", {"ON": "asserts"}),
        ("--build-mode", {"DEBUG": "debug"}),
        ("--targets-built", calculate_arch_features),
    ]
)

# Clean the module caches in the test build directory. This is necessary in an
# incremental build whenever clang changes underneath, so doing it once per
# lit.py invocation is close enough.
for cachedir in [config.clang_module_cache, config.lldb_module_cache]:
    if os.path.isdir(cachedir):
        lit_config.note("Deleting module cache at %s." % cachedir)
        shutil.rmtree(cachedir)

# lldb's default index cache directory, see ModuleListProperties(), for any
# test that ShTestLldb.execute() doesn't give a directory of its own.
# Start each lit.py invocation with it empty, so that the results don't depend
# on what earlier runs cached.
if os.path.isdir(config.lldb_index_cache):
    lit_config.note("Deleting index cache at %s." % config.lldb_index_cache)
    shutil.rmtree(config.lldb_index_cache)
config.environment["LLDB_DEFAULT_INDEX_CACHE_DIR"] = config.lldb_index_cache

# Set a default per-test timeout of 10 minutes. Setting a timeout per test
# requires that killProcessAndChildren() is supported on the platform and
# lit complains if the value is set but it is not supported.
supported, errormsg = lit_config.maxIndividualTestTimeIsSupported
if supported:
    config.maxIndividualTestTime = 600
else:
    lit_config.warning("Could not set a default per-test timeout. " + errormsg)


# If running tests natively, check for CPU features needed for some tests.

if "native" in config.available_features:
    cpuid_exe = lit.util.which("lit-cpuid", config.lldb_tools_dir)
    if cpuid_exe is None:
        lit_config.warning(
            "lit-cpuid not found, tests requiring CPU extensions will be skipped"
        )
    else:
        out, err, exitcode = lit.util.executeCommand([cpuid_exe])
        if exitcode == 0:
            for x in out.split():
                config.available_features.add("native-cpu-%s" % x)
        else:
            lit_config.warning("lit-cpuid failed: %s" % err)

if config.lldb_enable_python:
    config.available_features.add("python")

if config.lldb_enable_dynamic_scriptinterpreters:
    config.available_features.add("dynamic-scriptinterpreters")

if getattr(config, "lldb_enable_mte", False):
    config.available_features.add("lldb-mte")

if config.lldb_enable_lua:
    config.available_features.add("lua")

if config.lldb_enable_swift:
    config.available_features.add('swift')

if shutil.which("xz") is not None:
    config.available_features.add("xz")

if config.lldb_system_debugserver:
    config.available_features.add("system-debugserver")

if config.have_lldb_server:
    config.available_features.add("lldb-server")

if config.objc_gnustep_dir:
    config.available_features.add("objc-gnustep")
    if platform.system() == "Windows":
        # objc.dll must be in PATH since Windows has no rpath
        config.environment["PATH"] = os.path.pathsep.join(
            (
                os.path.join(config.objc_gnustep_dir, "lib"),
                config.environment.get("PATH", ""),
            )
        )

if config.enable_backtrace:
    config.available_features.add("backtrace")

if platform.system() == "Windows":
    config.environment["LLDB_USE_LLDB_SERVER"] = (
        "1" if getattr(config, "lldb_use_lldb_server", False) else "0"
    )
    # Use anonymous pipes instead of ConPTY for all tests. ConPTY injects VT
    # escape sequences into the output stream, which breaks tests that check
    # for specific stdout/stderr content.
    config.environment["LLDB_LAUNCH_FLAG_USE_PIPES"] = "1"

    # Windows has no rpath: shell-test inferiors must resolve the swiftCore
    # they were linked against (the one in the lldb shared-library dir) first,
    # or picking up the distribution runtime under Runtimes/ instead crashes
    # them with STATUS_ENTRYPOINT_NOT_FOUND. %lldb itself doesn't need this:
    # it's the distribution toolchain lldb (see helper/toolchain.py), which
    # binds its own runtime via side-by-side assemblies.
    win_paths = []
    if config.llvm_shlib_dir:
        win_paths.append(config.llvm_shlib_dir)
    runtime_bin = getattr(config, "test_inferior_runtime_bin", "") or ""
    if not runtime_bin:
        sysroot = getattr(config, "cmake_sysroot", "") or ""
        if sysroot:
            runtime_bin = os.path.join(sysroot, "usr", "bin")
    if runtime_bin and os.path.isdir(runtime_bin):
        win_paths.append(runtime_bin)
    if win_paths:
        win_paths.append(config.environment.get("PATH", ""))
        config.environment["PATH"] = os.path.pathsep.join(win_paths)

# NetBSD permits setting dbregs either if one is root
# or if user_set_dbregs is enabled
can_set_dbregs = True
if platform.system() == "NetBSD" and os.geteuid() != 0:
    try:
        output = (
            subprocess.check_output(
                ["/sbin/sysctl", "-n", "security.models.extensions.user_set_dbregs"]
            )
            .decode()
            .strip()
        )
        if output != "1":
            can_set_dbregs = False
    except subprocess.CalledProcessError:
        can_set_dbregs = False
# OpenBSD does not let a debugger set the debug registers.
if platform.system() == "OpenBSD":
    can_set_dbregs = False
if can_set_dbregs:
    config.available_features.add("dbregs-set")

if "LD_PRELOAD" in os.environ:
    config.available_features.add("ld_preload-present")

# Determine if a specific version of Xcode's linker contains a bug. We want to
# skip affected tests if they contain this bug.
if platform.system() == "Darwin":
    try:
        raw_version_details = subprocess.check_output(
            ("xcrun", "ld", "-version_details")
        )
        version_details = json.loads(raw_version_details)
        version = version_details.get("version", "0")
        version_tuple = tuple(int(x) for x in version.split("."))
        if (1000,) <= version_tuple <= (1109,):
            config.available_features.add("ld_new-bug")
    except:
        pass

    # Prevent tests from accidentally invoking the real dsymForUUID, which can
    # make slow network requests. Tests that need a working dsymForUUID mock
    # should override this.
    config.environment["LLDB_APPLE_DSYMFORUUID_EXECUTABLE"] = os.path.join(
        os.path.dirname(config.test_source_root), "Utils", "fake-dsymForUUID.sh"
    )

# Some shell tests dynamically link with python.dll and need to know the
# location of the Python libraries. This ensures that we use the same
# version of Python that was used to build lldb to run our tests.
config.environment["PYTHONHOME"] = config.python_root_dir
config.environment["PATH"] = os.path.pathsep.join(
    (config.python_root_dir, config.environment.get("PATH", ""))
)
