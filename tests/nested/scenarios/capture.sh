# capture(): another cell, regions, the clipboard.
. "$(dirname "$0")/../lib.sh"
size() { ffprobe -v error -show_entries stream=width,height -of csv=p=0 "$1"; }
colors() { # of the first and the last pixel
	ffmpeg -v error -i "$1" -f rawvideo -pix_fmt rgb24 - >"$TMP/raw"
	{ head -c 3 "$TMP/raw"; tail -c 3 "$TMP/raw"; } | od -An -tx1 | tr -d ' \n'
}
newest() { ls -t "$HOME"/foot-*.png | head -1; }
count() { ls "$HOME" | grep -c '^foot-.*\.png$'; }
start
# window 1 is all red, window 2 all blue; the newest is on the left
plain=$FOOT
FOOT="$plain -o colors.background=ff0000"; term 'printf "\033[?25l"; sleep 100'
FOOT="$plain -o colors.background=0000ff"; term 'printf "\033[?25l"; sleep 100'
input a:t s:300; shot before
cmd 'capture(1, full, save)'; sleep .7; shot saved
check "one file" "$(count)" 1
check "window 1" "$(colors "$(newest)")" ff0000ff0000
cmd 'capture(2, full, clipboard)'; sleep .7; shot copied
wl-paste -t image/png >"$TMP/clip.png"
check "offered as a picture only" "$(wl-paste -l)" image/png
check "window 2" "$(colors "$TMP/clip.png")" 0000ff0000ff

cmd 'capture(1, region, save)'; shot selecting
input move 800 200 down move 850 230 move 900 260 s:100 up; sleep .7; shot region
check "a second file" "$(count)" 2
check "size of the region" "$(size "$(newest)")" 100,60
check "color of the region" "$(colors "$(newest)")" ff0000ff0000
cmd 'capture(2, region, clipboard)'
input move 100 200 down move 150 220 move 180 240 s:100 up; sleep .7
wl-paste -t image/png >"$TMP/clip.png"
check "copied region" "$(size "$TMP/clip.png")" 80,40
check "its color" "$(colors "$TMP/clip.png")" 0000ff0000ff

cmd 'capture(1, region, save)'; input k:Escape s:200; shot cancelled
cmd 'capture(9, full, save)'; shot no-such-cell
input k:Escape; cmd 'capture(1, full)'; shot usage
check "nothing else saved" "$(count)" 2
finish
