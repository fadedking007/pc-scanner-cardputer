#!/bin/bash
# Tests PC Scanner for Cardputer on Linux, without a Cardputer, a Windows PC or BeamNG.
# Needs gcc, python3 with "pip install lupa pillow", and PowerShell (pwsh). Look for lines with FAIL.
# Pictures of the screens end up in /tmp/pc_scanner_card_tests as .pbm files.
set -e
here="$(cd "$(dirname "$0")" && pwd)"; app="$here/../Source/Cardputer app"; out=/tmp/pc_scanner_card_tests; rm -rf $out; mkdir -p $out; cd $out; code=0
gcc -g -O1 -w -fsanitize=address,undefined -DPC_COLOR -DCHECK_TEXT -I"$app/main" -I"$app/core" -I"$here" "$here/app_test.c" "$app"/main/{canvas,color,power,land,gauges,glass,blaze}.c "$app"/core/*.c -lm -o app_test
./app_test > app.log 2>&1 || code=1
grep -E "FAIL|BADSET|TOO LONG|runtime error" app.log | sort | uniq -c | head -20 || true
echo "Cardputer app: exit code $code, $(grep -cE 'FAIL|runtime error' app.log || true) problems"
for t in mod nav land zomboid; do python3 "$here/${t}_test.py" && echo "$t test: ran, read the lines above" || code=1; done
for f in PC_Scanner Installer Install_Cardputer; do
    F="$here/../Files/$f.ps1" pwsh -NoProfile -Command '$e=$null;$t=$null;[void][Management.Automation.Language.Parser]::ParseFile($env:F,[ref]$t,[ref]$e);"$(Split-Path $env:F -Leaf): $($e.Count) syntax errors"'
done
for t in cable card port force dent battery zomboid version temp route installer; do pwsh -NoProfile -File "$here/${t}_test.ps1" || code=1; done
exit $code
