#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-only
# Runs auval, pluginval (levels 5 and 10) and clap-validator on the installed Confine bundles.
# Output goes to build/validation/. Expects pluginval.app in /Applications and clap-validator on PATH
# (or in ~/.local/bin). Exits non-zero on the first failure.
set -u
cd "$(dirname "$0")/.."
out=build/validation
mkdir -p "$out"
pluginval=/Applications/pluginval.app/Contents/MacOS/pluginval
clapval=$(command -v clap-validator || echo "$HOME/.local/bin/clap-validator")
plugins="$HOME/Library/Audio/Plug-Ins"
status=0

auval -v aufx Cnfn Cnfp 2>&1 | grep -v '^objc\|HttpPostDelegate\|auvaltool\[' > "$out/auval.txt"
grep -q 'AU VALIDATION SUCCEEDED' "$out/auval.txt" && echo "auval: PASS" || { echo "auval: FAIL"; status=1; }

for level in 5 10; do
  for bundle in VST3/Confine.vst3 Components/Confine.component; do
    name=$(basename "$bundle")
    "$pluginval" --strictness-level "$level" --validate-in-process --timeout-ms 120000 "$plugins/$bundle" > "$out/pluginval-$name-$level.txt" 2>&1 \
      && echo "pluginval $name level $level: PASS" || { echo "pluginval $name level $level: FAIL"; status=1; }
  done
done

"$clapval" validate "$plugins/CLAP/Confine.clap" 2>&1 | sed 's/\x1b\[[0-9;]*m//g' > "$out/clap-validator.txt"
tail -1 "$out/clap-validator.txt"
grep -q ' 0 failed' "$out/clap-validator.txt" && echo "clap-validator: PASS" || { echo "clap-validator: FAIL"; status=1; }
exit $status
