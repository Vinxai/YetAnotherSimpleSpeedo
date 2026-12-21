# Draws the dial to a picture without the title: ./preview.sh out.png "<settings>" [x y w h]
#   ./preview.sh low.png "settings=0+1019*65536,nos=.5,fuel=.2,flags=16+64+512,gear=3,revs=.6"
# settings = size step + switches * 65536 (1023 = all, 1019 = all without HDR: use that for pictures).
# call=true,phone=1,phoneend=4,cards=.111 = looks at the phone from 1 s, call from 2 to 4 s, "call ended" until 5 s.
# race=.203 = the display of a race from 1.5 to 6 s, panel=true = the races to choose from, 2 to 4 s (with prompts=.7583).
# sizes=true goes through all sizes, one every half second.
# flags and the data block: source/plugin/speedo.cpp. white=300 = the HUD brightness in HDR. Add pop=true,trace=true,seconds=8 to log the popup move.
case "$1" in /*|?:*) out="$1";; *) out="$PWD/$1";; esac
cd "$(dirname "$0")"; S="$(cygpath -w "$PWD/../../compiled/scripts")"; CSC=/c/Windows/Microsoft.NET/Framework64/v4.0.30319/csc.exe
PIC="$PWD/../../build/Pic.exe" # run build.ps1 first
if [ ! -f "$PIC" ]; then # several previews can get here at once: each builds its own, the last one stays
  "$CSC" -nologo -r:System.Drawing.dll -out:"$(cygpath -w "$PIC.$$.exe")" Pic.cs || exit 1
  mv -f "$PIC.$$.exe" "$PIC" 2>/dev/null || rm -f "$PIC.$$.exe"
fi
work="../../build/preview-$$"; mkdir -p "$work" && cp harness.luau visemock.luau count.py "$work/" && cd "$work" || exit 1 # its own folder, so several can run at once
python count.py "$S/yass.luau" "$S/lib"
echo "return {w=3440,h=1440,seconds=3,storage={},dump=true,$2}" > cfg.luau
../../source/tests/luau.exe harness.luau > dump.txt 2>&1
grep -E "LIVE|rror|^LOG|TRACE" dump.txt | head -90 # VISE stops a script at 120000 STEPS in a frame or 16 MB
"$PIC" dump.txt "$(cygpath -w "$out")" ${3:-2560} ${4:-1020} ${5:-400} ${6:-420} "$S"
cd .. && rm -rf "./preview-$$"
