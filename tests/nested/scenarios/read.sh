# Text recognition, regions, selections.
. "$(dirname "$0")/../lib.sh"
start
term "exec cat > $TMP/drop"
term 'printf "\n\n\n\n\nThe quick brown fox\nSKILL alpha one\nother beta two\nSKILL gamma three\n"; sleep 100'
input a:t s:300
cmd 'type(1, pipe(read(2), !(grep SKILL), !(awk "{print \$2}"), !(tr "\n" " ")), "\n")'; sleep 1.5; shot typed
check "read, filtered and typed" "$(cat "$TMP/drop")" "alpha gamma "
input k:Escape; cmd 'read(region)'
input move 6 80 down move 60 130 move 300 160 move 301 160 s:100 up; sleep 1; shot region
input k:Escape; cmd read; sleep 1; shot whole
# last, because text recognition stumbles over a half highlighted line
input k:Escape s:50 a:t s:200 move 12 129 move 13 129 down move 60 129 move 110 129 move 111 129 up s:200 a:t s:300
cmd 'read(selection)'; shot selection; input m:4 k:c m:0 s:200
check "selection" "$(wl-paste -n)" "SKILL alpha"
finish
