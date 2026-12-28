# Rounded corners, above all while a window moves: nothing square, nothing left
# behind. Compare the pictures with those of HDR=1, which draws them itself.
. "$(dirname "$0")/../lib.sh"
WIN='printf "\033[44m\033[2J\033[?25l"; sleep 100'
ends() { # <x> <y> <width> <height>: the colors in the corners of this box
	pixel "$1" "$2"; pixel $(($1 + $3 - 1)) "$2"
	pixel "$1" $(($2 + $4 - 1)); pixel $(($1 + $3 - 1)) $(($2 + $4 - 1))
}
BG=9a9a609a9a609a9a609a9a60
start "!:=border.radius=24=:!" "!:=border.width=4=:!" \
	"$(block mouse "Alt + Left -> drag move")" \
	"$(block windows "app=foot -> float, width=400, height=300, x=0, y=0")"
term "$WIN"; shot still
check "still" "$(ends 440 210 400 300)" $BG
input move 640 360 m:8 down move 650 365 move 700 400 move 790 460 s:200
shot dragged
check "while dragging" "$(ends 590 310 400 300)" $BG
input move 790 460 m:8 down move 700 200 up m:0 s:300
shot moved
input a:q s:400
check "nothing is left" "$(grim -t ppm - | tail -c +17 | od -An -v -tx1 -w3 | sort -u | tr -d ' \n')" 9a9a60
finish
