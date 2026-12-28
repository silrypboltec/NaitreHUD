# Replacing in the scroller layout, recover in fullscreen.
LAYOUT=scroller
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!"
for n in one two three; do term "figlet $n; sleep 100"; done
input a:t s:400; shot before
input a:j s:400; cmd "launch(!(foot -c /dev/null sh -c 'figlet new; sleep 60'))"; sleep .9; shot replaced
input a:t a:t s:400 a:f s:300 move 640 300; cmd recover; sleep .4; shot recovered-fullscreen
input a:f s:400; shot recovered
finish
