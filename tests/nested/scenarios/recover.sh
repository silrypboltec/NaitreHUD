# Replacing a window twice, cycling through all three, closing them.
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!"
term "seq 100; sleep 100"; term "figlet one; sleep 100"; input a:t s:300
click 1000 28; cmd "launch(!(foot -c /dev/null sh -c 'figlet two; sleep 60'))"; sleep .8
click 1000 28; cmd "launch(!(foot -c /dev/null sh -c 'figlet three; sleep 60'))"; sleep .8; shot three
click 1000 28; cmd recover; sleep .3; shot two
input k:Up k:Return s:400; shot one
input k:Up k:Return s:400; shot three-again
input a:q s:500; shot closed-three
input a:q s:500; shot closed-next
input a:q s:500; shot closed-last
finish
