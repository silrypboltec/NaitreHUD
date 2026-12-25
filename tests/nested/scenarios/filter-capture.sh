# Colour filters and screenshots of a window.
. "$(dirname "$0")/../lib.sh"
start
term "sleep 100"; term 'printf "\n\n\n\n\033[41m      \033[42m      \033[44m      \033[0m\n"; sleep 100'
input a:t s:300
for f in monochrome invert red; do cmd "filter($f)"; shot $f; done
cmd "filter(red)"; shot off
cmd "filter(pink)"; shot unknown
cmd 'capture(2, full, save)'; sleep .7
check "saved a screenshot" "$(ls "$HOME" | grep -c '^foot-.*\.png$')" 1
cmd "filter(green)"; cmd exit; sleep .5
finish
