# Terminal swallowing with replaced windows, killing a hidden one.
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!" "$(block windows "app=termy -> terminal")"
$FOOT -a termy sh -c "sleep 1; foot -c /dev/null sh -c 'figlet child; sleep 40'" >/dev/null 2>&1 & TERMINAL=$!
sleep .8; input a:t s:200; shot terminal; sleep 1.2; input a:t a:t s:300; shot child
cmd "launch(!(foot -c /dev/null sh -c 'figlet over; sleep 40'))"; sleep 1; shot replaced
input a:t a:t s:200; cmd recover; shot recovered
kill $TERMINAL; sleep .5; shot terminal-killed
input a:t a:t s:200; cmd recover; shot recovered-again
input a:q s:400; shot closed
finish
