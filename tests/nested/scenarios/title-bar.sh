# cell_swallows_window=1: typing, fullscreen, floating, maximized, off again.
. "$(dirname "$0")/../lib.sh"
start cell_swallows_window=1
term "seq 100; sleep 100"; term "seq 100; sleep 100"
shot off; input a:t s:300 "t:calc(1+2" s:200; shot on
cmd ")"; input a:f s:400; shot fullscreen
input a:f s:300 a:g s:400; shot floating
input a:g s:200 a:x s:300; shot maximized
input a:x s:300 a:t s:300; shot off-again
input a:t s:300 a:q s:500; shot closed
finish
