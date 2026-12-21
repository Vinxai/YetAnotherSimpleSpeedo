# Draws both styles in many states and checks VISE's limits: ./looks.sh [folder] (default build/looks)
# Look at the pictures after every change of the drawing. To see that nothing else changed: source/tools/compare.ps1
cd "$(dirname "$0")"; out="${1:-../../build/looks}"; mkdir -p "$out"; out="$(cd "$out" && pwd -W 2>/dev/null || pwd)"; rm -f "$out"/*.log
one() { # name, size, switches, the rest
  number=$((number + 1)); [ $((number % 5)) = 0 ] && wait # five at a time
  check "$@" > "$out/$(printf %02d $number).log" &
}
check() {
  line=$(./preview.sh "$out/$1.png" "settings=$2+$3*65536,seconds=3.2,$4" ${5:-2560 960 440 480} 2>&1 | grep -E 'STEPS|rror' | head -1)
  steps=$(echo "$line" | sed -n 's/.*STEPS[^0-9]*\([0-9]*\).*/\1/p'); memory=$(echo "$line" | sed -n 's/.*MEMORY[^0-9]*\([0-9]*\).*/\1/p')
  if [ "${steps:-999999}" -lt 100000 ] && [ "${memory:-99}" -lt 13 ]; then echo "ok    $1: $steps steps, $memory MB"; else echo "FAIL  $1: $line"; fi
}
for style in rounded square; do
  s=1019; [ $style = square ] && s=3067
  one $style-normal 1 $s "nos=.5,fuel=.62,flags=512+128+4096,gear=3,revs=.58"
  one $style-shift 1 $s "nos=.35,fuel=.2,flags=1024+16+2048+32,gear=5,revs=.97,speed=52"
  one $style-electric-reverse 1 $s "fuel=.8,flags=8192+128,gear=0,revs=.2,speed=3"
  one $style-empty 1 $s "nos=0,fuel=.01,flags=512+32,gear=1,revs=.02,speed=0"
  one $style-boat 1 $((s + 24576)) "fuel=.86,flags=524288+2097152+67108864+134217728,gear=0,revs=.2,speed=4" # anchor down, underglow on, reverse
  one $style-plane 1 $((s + 24576)) "fuel=.7,flags=1048576+4194304+8388608+512,gear=1,revs=.97,speed=80" # landing gear down
  one $style-smallest 0 $s "nos=1,fuel=.1,flags=512,gear=10,revs=1,speed=99"
  one $style-biggest-hdr 5 $((s + 4)) "white=300,ramp=true,nosramp=true,fuel=.6,flags=512,gear=2" "2050 700 1000 740"
done
wait; cat "$out"/*.log; ! grep -q FAIL "$out"/*.log
