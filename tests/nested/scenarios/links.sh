# Linking two windows and sending output through the link.
. "$(dirname "$0")/../lib.sh"
start
term "exec cat > $TMP/drop"; term "sleep 100"; input a:t s:300
input m:1 s:1700 m:0 & held=$!; sleep .2
input move 300 300 move 301 300 down move 400 400 move 600 500 move 1000 400 move 1001 400 up; wait $held
shot linked
click 100 30; cmd '!(printf "one\ntwo")'; sleep .4; shot sent
click 800 30; input k:Escape s:50 't:type(1, calc(stdin * 2), "\n")' s:50
click 100 30; cmd 'calc(50)'; sleep .2; shot stored
click 800 30; input k:Return s:400
check "stdin came through the link" "$(cat "$TMP/drop")" 100
input m:1 s:700 m:0 & held=$!; sleep .2; click 300 300; wait $held; sleep .2; shot unlinked
finish
