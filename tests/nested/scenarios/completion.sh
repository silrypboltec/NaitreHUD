# Suggestions, history, copying and pasting in the prompt.
. "$(dirname "$0")/../lib.sh"
start
term "sleep 100"; input a:t s:300 k:Tab s:200; shot all-commands
input t:fi k:Tab s:100 t:m k:Tab s:100; shot filter
input k:Escape s:100; cmd "calc(1+2)"; cmd bogus; input t:dra s:100 k:Up s:150; shot last
input k:Up s:100; shot older
input k:Down k:Down s:150; shot draft-again
input k:Escape s:100; cmd "calc(40+2)"; input m:4 k:c m:0 s:200
check "copied the result" "$(wl-paste -n)" 42
input k:Escape s:100 "t:string(" m:4 k:v m:0 s:300; shot pasted
printf 'two\nlines' | wl-copy; sleep .3
input k:Escape s:100 m:4 k:v m:0 s:300; shot pasted-lines
finish
