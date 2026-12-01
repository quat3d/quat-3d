#!/usr/bin/env bash
# CI's Linux test run over build/release (ci.yml: linux-build on the
# pull-request tier, linux-tests on the full tier, #270). CI_FULL=true runs
# the full tier.
#
# Mesa's software Vulkan driver. The manifest's file name differs between
# distro releases (lvp_icd.json on Ubuntu 24.04, lvp_icd.<arch>.json
# elsewhere), so it is found instead of hard-coded. QUAT_VALIDATION (set by
# the workflow): the GPU tests run under the validation layer, and any
# error-severity message fails the test that caused it
# (tests/support/gpu_context.hpp).
# Full tier: every test but the smoke subset (a subset of engine_tests_gpu).
# Pull-request tier: every test without a GPU label, then the smoke subset
# (tests/CMakeLists.txt, ENGINE_GPU_SMOKE_SUITES).
# Both include the engine SDK guards (label sdk, ROADMAP P8): install into a
# fresh prefix, build + test examples/sdk-consumer against it alone,
# self-contained public headers, refusals, layering.
set -uo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT" || exit 2
icd=$(find /usr/share/vulkan/icd.d -name 'lvp_icd*.json' | sort | head -n1)
echo "Using Vulkan ICD: $icd"
export VK_ICD_FILENAMES="$icd"

if [ "${CI_FULL:-}" = true ]; then
  ctest --test-dir build/release --output-on-failure --timeout 1800 -LE '^gpu-smoke$'
  exit
fi
# -LE is a regular expression: 'gpu' excludes gpu and gpu-smoke.
status=0
ctest --test-dir build/release --output-on-failure --timeout 1800 -LE gpu || status=1
ctest --test-dir build/release --output-on-failure --timeout 1800 -L '^gpu-smoke$' || status=1
exit "$status"
