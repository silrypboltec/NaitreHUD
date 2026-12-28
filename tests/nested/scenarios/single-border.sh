# The contents stay inside the border when it returns for a second window.
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!" "!:=border.when.single=off=:!" "!:=gaps.smart=on=:!"
term "seq 100; sleep 100"; input a:t s:400; shot single
input a:n s:300; cmd "launch(!(foot -c /dev/null sleep 50))"; sleep 1; shot two
check "right border of the first window" "$(pixel 1268 400)" 555544
finish
