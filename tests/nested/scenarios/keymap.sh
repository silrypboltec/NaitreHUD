# The list of key bindings: opening, scrolling, closing, and who has the keys.
AKUTEN=1 LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start "!:=out=$TMP/out=:!" \
	"!:< arranging:keys" "  Alt + Shift + i -> keymap" ">:!" \
	"!:< many:keys" "  Super + F1..9 -> workspace 1..9" \
	"$(for i in $(seq 30); do echo "  Super + code:$((i + 9)) -> run echo $i, and a long command that does not fit into the width of the list >> \$out"; done)" ">:!"
toggle() { input m:9 k:i m:0 s:300; }
color() { pixel 640 "${1:-360}"; }
term "cat >$TMP/typed"
input move 100 100 s:200
before=$(color)
toggle; shot open
check "opens" "$([ "$(color)" != "$before" ] && echo yes)" yes
input t:x k:Return k:Page_Down s:200; shot page-down
input k:End k:Up s:200; shot end
toggle; check "the same keys close it" "$(color)" "$before"
input t:a k:Return s:200
check "the window has the keys again" "$(cat "$TMP/typed")" a
toggle; input k:Escape s:300
check "Escape closes it" "$(color)" "$before"
input t:b k:Return s:200
check "and again" "$(tail -n 1 "$TMP/typed")" b
toggle; shot reopened
input a:f s:400; shot above-fullscreen
input a:f s:300 k:Escape s:200
toggle; toggle

# from a prompt, which gets the keys back
input a:n s:200 t:calc s:200
toggle; input k:Escape s:200
input "t:(6*7)" k:Return s:300; shot prompt-again

# dragging
toggle; input move 640 100 down move 500 200 up s:200; shot moved
input k:Escape s:200
finish
