# Output as a block: moving its text, scrolling, filters, closing.
. "$(dirname "$0")/../lib.sh"
start
term "exec cat > $TMP/drop"; term "sleep 100"
input a:t s:300; cmd '!(seq 1 40)'; sleep .4
input move 500 60 move 501 60 rdown rup s:300; shot block
input move 100 500 move 101 500 wheel wheel s:200; shot scrolled
cmd 'pipe(3, !(tail -2), 1)'; sleep .4
cmd 'type(1, "\n")'; sleep .3
check "a block as input" "$(tr '\n' '|' <"$TMP/drop")" "39|40|"
cmd 'filter(red)'; cmd 'capture(3, full, save)'; sleep .5
check "saved a picture of it" "$(ls "$HOME" | grep -c '\.png$')" 1
input a:t s:200; shot stays-without-prompts
input a:t s:200; cmd exit; shot closed
finish
