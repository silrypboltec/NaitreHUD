# X11 windows: launching, recognition, recover.
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!"
input a:n s:300; cmd "launch(!(xterm -fa monospace -fs 14 -e sh -c 'printf \"\n\nX11 window text\n\"; exec cat'))"; sleep 2; shot launched
input t:abc k:Return s:300 a:t s:400; cmd read; sleep 1.2; shot read
input k:Escape s:100; cmd "launch(!(foot -c /dev/null sleep 50))"; sleep 1; shot replaced
input a:t a:t s:300; cmd recover; sleep .5; shot recovered
finish
