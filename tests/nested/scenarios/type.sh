# Typing into Wayland and X11 windows, key repeat, giving the keys back.
. "$(dirname "$0")/../lib.sh"
start
DISPLAY=$(xdisplay) xterm -e sh -c "exec cat > $TMP/x11" >/dev/null 2>&1 & APPS="$APPS $!"; sleep 2
term "exec cat > $TMP/wayland"
input a:t s:300
cmd 'type(1, "Hello X11\n")'; shot typed
cmd 'type(1, "\nA_b (2) @~\n")'; sleep .3
cmd 'type(9, string(hi))'; shot no-such-cell
input k:Escape s:50 h:x:900 s:100; shot key-repeat
input k:Escape s:50 k:Escape s:50 t:toapp k:Return s:200
check "typed into X11" "$(tr '\n' '|' <"$TMP/x11")" "Hello X11||A_b (2) @~|"
check "keys go to the window after Escape" "$(cat "$TMP/wayland")" toapp
finish
