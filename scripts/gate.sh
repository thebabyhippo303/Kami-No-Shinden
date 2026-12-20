#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
# Verify clean, game-agnostic Kami-No-Shinden host build and tests.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

# 1. No game-specific symbols, disc IDs, or legacy port prefixes in src/ or android/
if grep -rnE "\b(BEY_|beyblade-gc|hm-gc|shadow-gc|BEYL|SBKL|bey_host_main|bey_android_renderer_loaded|GBTE70|GYWEE9|GUPE8P|Beyblade VForce)\b|'S', 'B', 'K', 'L'" src/ android/ CMakeLists.txt; then
  echo "gate: FAIL: game-specific identifier found in shared host" >&2
  exit 1
fi

# 2. No tracked binary artifacts
if git ls-files | grep -iE '\.(iso|gcm|rvz|dol|rel|so|dll|exe|apk|zip|raw)$'; then
  echo "gate: FAIL: binary artifact tracked in git" >&2
  exit 1
fi

# 3. Clean Linux configure, build, and ctest
cmake -S "$ROOT" -B "$ROOT/build" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build "$ROOT/build" -j"$(nproc)"
ctest --test-dir "$ROOT/build" --output-on-failure

# 4. Smoke --help output
"$ROOT/build/kami-gc" --help | grep -q "kami-gc --core"
echo "gate: PASS"
