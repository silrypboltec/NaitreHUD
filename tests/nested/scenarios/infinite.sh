# A window growing out of its prompt, previews, panning.
LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start "!:=animation.enable=on=:!" "!:=prompt.titlebar=on=:!"
input a:n s:300 "t:launch(!(foot -c /dev/null sh -c 'figlet grow; sleep 60'))" s:200 k:Return
for i in 1 2 3 4 5 6; do shot grow; done; sleep .6; shot grown
input a:t s:300; cmd "launch(!(foot -c /dev/null sh -c 'figlet two; sleep 60'))"; sleep .8; shot replaced
input a:t a:t s:300; cmd recover; sleep .5; shot recovered
input m:8 move 640 300 wheel wheel wheel m:0; shot panned
finish
