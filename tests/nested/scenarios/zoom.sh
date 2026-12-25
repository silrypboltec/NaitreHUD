# The infinite layout at 0.5x.
ZOOM=1 LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start animations=1 cell_swallows_window=1
term 'printf "\n\n\nZOOMED sample\n"; sleep 100'; input a:t s:300
cmd read; sleep 1; shot read
cmd "filter(invert)"; shot inverted
input k:Escape s:50; cmd "launch(!(foot -c /dev/null sh -c 'figlet two; sleep 60'))"; sleep .9; shot replaced
input a:t a:t s:200 a:n s:300; cmd "launch(!(foot -c /dev/null sh -c 'figlet new; sleep 60'))"; sleep .9; shot launched
finish
