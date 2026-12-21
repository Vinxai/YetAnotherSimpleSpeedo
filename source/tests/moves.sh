# Where the dial is, once a second, in every situation that moves it. Compares with moves.txt: ./moves.sh
# After a wanted change of the places: ./moves.sh > moves.txt, and read the difference in git before committing.
# x and y are the top left corner of the dial's texture (124 units). Switches: 1019 = all, +1024 at the screen edge, +4096 In Races left.
cd "$(dirname "$0")"
one() { # name, screen, settings
  size=${2%x*},h=${2#*x}
  number=$((number + 1)); [ $((number % 6)) = 0 ] && wait # six at a time
  { echo "$1: $(./preview.sh "../../build/moves/$number.png" "w=$size,trace=true,every=60,seconds=8,fuel=.6,flags=512,gear=2,$3" 0 0 8 8 2>&1 | grep -E 'TRACE|rror' | sed 's/TRACE //; s/ a=.*//' | tr '\n' ';')" > "../../build/moves/$(printf %02d $number).txt"; } &
}
all() {
  C="settings=1+1019*65536"; L="settings=1+5115*65536"; E="settings=1+2043*65536"; R="race=.2028,left=.875"
  one "nothing on" 3440x1440 "$C"
  one "card" 3440x1440 "$C,call=true,cards=.2"
  one "phone out and a call" 3440x1440 "$C,phone=1,phoneend=4,call=true,cards=.111"
  one "prompts" 3440x1440 "$C,prompts=.8217"
  one "card above prompts: only up" 3440x1440 "$C,prompts=.8217,call=true,cards=.2"
  one "panel: left, not up" 3440x1440 "$C,panel=true,prompts=.7583"
  one "panel and card" 3440x1440 "$C,panel=true,prompts=.7583,call=true,cards=.45"
  one "race: up" 3440x1440 "$C,$R"
  one "race and card: higher, then back" 3440x1440 "$C,$R,call=true,cards=.31"
  one "race, Hide: still up" 3440x1440 "$C+256,$R"
  one "race, Do Nothing" 3440x1440 "$C+512,$R"
  one "race, left" 3440x1440 "$L,$R"
  one "race, left, and card" 3440x1440 "$L,$R,call=true,cards=.31"
  one "race, left, and prompts" 3440x1440 "$L,$R,prompts=.815"
  one "race, left, edge not known" 3440x1440 "$L,race=.2028"
  one "screen edge" 3440x1440 "$E,$R,call=true,cards=.31,phone=1,phoneend=4"
  one "screen edge, 32:9" 5120x1440 "$E,call=true,cards=.31"
  one "screen edge, 2.0x: reaches the cards" 3440x1440 "settings=5+2043*65536,call=true,cards=.2"
  one "16:9" 2560x1440 "$C"
  one "16:9, 2.0x" 2560x1440 "settings=5+1019*65536"
  one "1080p, 0.75x" 1920x1080 "settings=0+1019*65536"
  one "4K, 1.5x" 3840x2160 "settings=3+1019*65536"
}
mkdir -p ../../build/moves; rm -f ../../build/moves/*.txt; number=0; all; wait; cat ../../build/moves/*.txt > ../../build/moves.txt
if [ -t 1 ] || [ "$1" = check ]; then
  if diff moves.txt ../../build/moves.txt; then echo "ok    the dial's places are as in moves.txt"; else echo "FAIL  the dial's places are not as in moves.txt"; exit 1; fi
else cat ../../build/moves.txt; fi
