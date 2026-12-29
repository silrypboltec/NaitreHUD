# hud-msg get cursorpos: position, monitor and left button.
. "$(dirname "$0")/../lib.sh"
start "$(block mouse "Super + left -> move window")"
export NAITRE_INSTANCE_SIGNATURE=$TMP/naitre-$NAITRE.sock
term "sleep 100"
pos() { timeout 10 "$OUT/build${HDR:+-hdr}/hud-msg" get cursorpos; }
input move 300 200 s:100
check "position" "$(pos)" '{"x":300.00,"y":200.00,"monitor":"WL-1","left_button":false}'
input move 640 360 down s:800 up &
sleep .4
check "held" "$(pos)" '{"x":640.00,"y":360.00,"monitor":"WL-1","left_button":true}'
wait $!
check "released" "$(pos | grep -o '"left.*')" '"left_button":false}'
input m:64 down s:800 up m:0 &
sleep .4
check "held by a binding" "$(pos | grep -o '"left.*')" '"left_button":true}'
wait $!
check "released by a binding" "$(pos | grep -o '"left.*')" '"left_button":false}'
finish
