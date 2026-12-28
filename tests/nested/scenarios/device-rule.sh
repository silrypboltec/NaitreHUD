# Rules for pointer devices, and freeing them on reload. There are no libinput
# devices here, so whether a device gets its speed has to be tried by hand.
. "$(dirname "$0")/../lib.sh"
start "!:=pointer.accel=flat=:!" "$(block devices \
	"TPPS/2 IBM TrackPoint -> accel=flat, speed=-0.4" \
	"MX Master -> speed=7" \
	" -> speed=1" \
	"x -> accel=fast" \
	"x -> sped=1")" \
	"$(block keys "Alt + r -> reload")"
errors() { grep -c "$1" "$OUT/$T.log"; }
check "rule without a name" "$(errors 'nothing on one side of ->')" 1
check "unknown profile" "$(errors 'accel is one of flat, adaptive, not "fast"')" 1
check "unknown setting" "$(errors '"sped" is not known here')" 1
input a:r s:300 a:r s:300
check "reloaded twice" "$(errors 'nothing on one side of ->')" 3
finish
