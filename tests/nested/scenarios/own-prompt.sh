# Prompts without a window.
. "$(dirname "$0")/../lib.sh"
start
input a:n s:300; shot empty
cmd 'calc(6*7)'; input a:n s:200; cmd '!(seq 3)'; sleep .3; shot two
cmd 'exit(1)'; sleep .2; shot renumbered
cmd "launch(!(foot -c /dev/null sleep 4712))"; sleep 1; shot launched
check "window opened" "$(running '^foot.* sleep 4712')" 1
finish
