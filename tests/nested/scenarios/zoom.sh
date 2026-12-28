# The infinite layout at 0.5x.
ZOOM=1 LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start "!:=animation.enable=on=:!" "!:=prompt.titlebar=on=:!"
term 'printf "\n\n\nZOOMED sample\n"; sleep 100'; input a:t s:300
cmd read; sleep 1; shot read
cmd "filter(invert)"; shot inverted
cmd 'capture(1, region, save)'
input move 600 320 down move 620 340 move 650 360 s:100 up; sleep .7; shot region
check "region in full resolution" "$(ffprobe -v error -show_entries stream=width,height -of csv=p=0 "$HOME"/foot-*.png)" 100,80
input k:Escape s:50; cmd "launch(!(foot -c /dev/null sh -c 'figlet two; sleep 60'))"; sleep .9; shot replaced
input a:t a:t s:200 a:n s:300; cmd "launch(!(foot -c /dev/null sh -c 'figlet new; sleep 60'))"; sleep .9; shot launched
finish
