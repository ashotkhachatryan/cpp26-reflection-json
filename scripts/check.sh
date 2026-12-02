#!/usr/bin/env bash
# Configure, build and test every CMake preset, then print a summary.
#
#   scripts/check.sh               all presets: debug asan coverage release
#   scripts/check.sh debug asan    only the named presets
#
# Each preset's full output goes to build/logs/<preset>.log. The script exits
# with status 1 if any preset fails to configure, build or pass its tests.
set -u

cd "$(dirname "$0")/.."

if [ $# -gt 0 ]; then
    presets=("$@")
else
    presets=(debug asan coverage release)
fi

jobs=$(nproc 2>/dev/null || echo 4)
mkdir -p build/logs

failed=0
summary=()
for preset in "${presets[@]}"; do
    log="build/logs/$preset.log"
    echo "== $preset"
    stage=configure
    if cmake --preset "$preset" >"$log" 2>&1; then
        stage=build
        if cmake --build --preset "$preset" --parallel "$jobs" >>"$log" 2>&1; then
            stage=test
            if ctest --preset "$preset" --parallel "$jobs" >>"$log" 2>&1; then
                stage=
            fi
        fi
    fi

    if [ -z "$stage" ]; then
        tests=$(grep -E 'tests passed' "$log" | tail -1)
        summary+=("PASS  $preset  ($tests)")
    else
        failed=1
        summary+=("FAIL  $preset  ($stage failed, see $log)")
        tail -n 20 "$log"
    fi
done

echo
echo "Summary"
printf '  %s\n' "${summary[@]}"
exit $failed
