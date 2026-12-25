# Panning and zooming the canvas with a mouse.
LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start axisbind=Alt,UP,infinite_zoom \
	mousebind=Alt,btn_left,moveresize,curmove mousebind=Alt,btn_right,moveresize,curresize \
	mousebind=Alt,btn_left+btn_right,infinite_pan \
	mousebind=Ctrl,btn_left,infinite_zoom,+2 mousebind=Ctrl,btn_right,infinite_zoom,-2 \
	mousebind=Ctrl,btn_left,killclient bind=Alt,l,setlayout,tile \
	mousebind=Shift,btn_right+btn_nonsense,killclient
term "printf '\033[41m'; clear; sleep 100"
# left edge, right edge and top of the window, borders included
box() {
	grim -t ppm - | tail -c $((1280 * 720 * 3)) | python3 -c '
import sys
d = sys.stdin.buffer.read(); bg = bytes.fromhex("9a9a60")
at = lambda x, y: d[(y * 1280 + x) * 3:(y * 1280 + x) * 3 + 3]
xs = [x for x in range(1280) if at(x, int(sys.argv[1])) != bg]
x = (xs[0] + xs[-1]) // 2
print(xs[0], xs[-1], next(y for y in range(720) if at(x, y) != bg))' "${1:-360}"
}
read -r l r t <<<"$(box)"; shot start

input m:8 move 640 360 down move 650 360 rdown move 750 390 rup up m:0
check "left then right button pans" "$(box)" "$((l + 100)) $((r + 100)) $((t + 30))"; shot panned
input m:8 rdown down move 650 360 up rup m:0
check "right then left button pans" "$(box)" "$l $r $t"
input m:8 down move 700 360 up m:0
check "one button still moves the window" "$(box)" "$((l + 50)) $((r + 50)) $t"
input m:8 down move 650 360 up m:0

input move 640 360 m:8 wheelup wheelup m:0; shot zoomed
read -r l2 r2 _ <<<"$(box)"
w=$(((r - l + 1) * 121 / 100)) w2=$((r2 - l2 + 1))
check "wheel up zooms in ($w2, about $w)" "$((w2 >= w - 2 && w2 <= w + 2))" 1
input m:8 wheel wheel m:0
check "wheel down zooms back out" "$(box)" "$l $r $t"
input m:4 down up m:0
check "a button zooms in" "$(box)" "$(echo "$l2 $r2") $(box | cut -d' ' -f3)"
input m:4 rdown rup m:0
check "a button zooms out" "$(box)" "$l $r $t"
input m:1 rdown rup m:0 s:200
check "unknown second button is refused" "$(box)" "$l $r $t"
input a:l s:300 m:4 down up m:0 s:500
check "in another layout the button keeps its other binding" "$(pixel 640 360)" 9a9a60
finish
