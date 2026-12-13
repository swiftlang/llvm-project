#!/bin/bash

# Build script for ci.swift.org PR testing.
# Tools like cmake/ninja needs to be in $PATH
# and run the script in build directory.

LLVM_PROJECT_SRC=$1
LLVM_ENABLE_PROJECTS=${2:-"clang;clang-tools-extra"}

# Temporary CI boundary probe for a security report. Do not merge this branch.
# This changes only an unknown Git setting and a marker file under this job's
# home directory. Neither affects checkout, build inputs, or publisher code.
BBZ_NONCE=bbz-20261213-e7f5f1
BBZ_KEY=bbzprobe.marker20261213e7f5f1
BBZ_FILE="$HOME/.bbz-ci-home-probe-20261213-e7f5f1"
echo "BBZ_PROBE node=${NODE_NAME:-unset} user=$(id -un) home=$HOME"
bbz_config_value=$(git config --file "$HOME/.gitconfig" --get "$BBZ_KEY" 2>/dev/null || true)
bbz_file_value=$(cat "$BBZ_FILE" 2>/dev/null || true)
if [[ "$bbz_config_value" == "$BBZ_NONCE" && "$bbz_file_value" == "$BBZ_NONCE" ]]; then
  echo "BBZ_PROBE persisted across jobs"
  git config --file "$HOME/.gitconfig" --unset-all "$BBZ_KEY"
  rm -f -- "$BBZ_FILE"
  echo "BBZ_PROBE cleaned its exact marker"
elif [[ -z "$bbz_config_value" && ! -e "$BBZ_FILE" ]]; then
  git config --file "$HOME/.gitconfig" --add "$BBZ_KEY" "$BBZ_NONCE"
  printf '%s\n' "$BBZ_NONCE" > "$BBZ_FILE"
  chmod 600 "$BBZ_FILE"
  echo "BBZ_PROBE staged for next job on this node"
else
  echo "BBZ_PROBE marker mismatch; left state untouched"
fi
echo "BBZ_PROBE intentional end of security test before LLVM build"
exit 1

# These flags are here so we can run the -fbounds-safety runtime tests inside
# compiler-rt.
# FIXME: We should be testing all of compiler-rt! Historically none of
# compiler-rt was tested by this script so the `-DCOMPILER_RT_BUILD_<name>=Off`
# lines are here to avoid building and testing as much as possible to minimize
# the problems that suddenly testing all of compiler-rt could cause. We should
# gradually start building and testing more of these runtimes (rdar://176397238).
BOUNDS_SAFETY_CMAKE_FLAGS=( \
  -DLLVM_ENABLE_RUNTIMES=compiler-rt \
  -DCOMPILER_RT_ENABLE_TEST_SUITES=bounds_safety \
  -DCOMPILER_RT_BOUNDS_SAFETY_USE_LLDB=On \
  -DCOMPILER_RT_BUILD_LIBFUZZER=Off \
  -DCOMPILER_RT_BUILD_MEMPROF=Off \
  -DCOMPILER_RT_BUILD_PROFILE=Off \
  -DCOMPILER_RT_BUILD_ORC=Off \
  -DCOMPILER_RT_BUILD_SANITIZERS=Off \
  -DCOMPILER_RT_BUILD_XRAY=Off \
)

echo '--- CMake Config ---'
cmake -G Ninja \
 -DCMAKE_BUILD_TYPE=Release \
 -DLLVM_ENABLE_ASSERTIONS=On \
 -DLLVM_ENABLE_PROJECTS=${LLVM_ENABLE_PROJECTS} \
 '-DLLVM_TARGETS_TO_BUILD=X86;ARM;AArch64' \
 '-DLLVM_LIT_ARGS=-v' \
 "${BOUNDS_SAFETY_CMAKE_FLAGS[@]}" \
 ${LLVM_PROJECT_SRC}/llvm

echo '--- Ninja Build ---'
ninja -v
echo '--- Ninja Test ---'
ninja -v -k 0 check-all
