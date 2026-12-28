# Cell commands from outside, and pictures of the whole screen.
. "$(dirname "$0")/../lib.sh"
start "$(block keys "Alt + p -> spawn $OUT/build/hud-msg cell capture" \
	"Alt + o -> spawn $OUT/build/hud-msg cell capture(region)")"
export NAITRE_INSTANCE_SIGNATURE=$TMP/naitre-$NAITRE.sock
msg() { timeout 10 "$OUT/build/hud-msg" cell "$@" 2>&1; echo "=$?"; }
size() { ffprobe -v error -show_entries stream=width,height -of csv=p=0 "$1"; }
clip() { wl-paste -t image/png >"$TMP/clip.png"; size "$TMP/clip.png"; }
color() { # <x> <y> in the copied picture
	ffmpeg -v error -i "$TMP/clip.png" -vf "crop=1:1:$1:$2" -f rawvideo -pix_fmt rgb24 - |
		od -An -tx1 | tr -d ' \n'
}
region() { input move "$1" "$2" down move $(($1 + 40)) $(($2 + 20)) move "$3" "$4" s:100 up; }

# nothing is focused
input a:p s:1200
check "whole empty screen" "$(clip)" 1280,720
check "no prompt in the picture" "$(color 640 250)" 9a9a60
check "capture alone" "$(msg capture)" "copied to the clipboard
=0"
check "no cell left behind" "$(msg 'type(2, string(x))' | head -1)" "no cell 2"
check "a prompt opened instead" "$(msg 'calc(1+2)')" "3
=0"
shot own-prompt
check "closed" "$(msg exit)" "closed
=0"

# prompts are off, the focused window is 2
term 'printf "\n\n\n\n\nThe quick brown fox\n"; sleep 100'
term "exec cat > $TMP/drop"
check "calculation" "$(msg 'calc(6*7)')" "42
=0"
check "unknown command" "$(msg bogus)" "unknown command, Tab lists them all
=1"
check "bad usage" "$(msg 'type(1')" "usage: type(<cell>, string(text))
=1"
check "no such cell" "$(msg 'read(9)')" "no cell 9
=1"
check "no such cell to capture" "$(msg 'capture(9, region, clipboard)')" "no cell 9
=1"
check "several lines" "$(msg '!(echo a; echo b)')" "a
b
=0"
check "line break in the command" "$(msg "!(echo a
)" | tail -1)" "=1"
check "large output" "$(msg '!(seq 100000)' | md5sum)" "$({ seq 100000; echo =0; } | md5sum)"
check "stdout is only the text" "$("$OUT/build/hud-msg" cell read\(9\) 2>/dev/null)" ""
check "typed" "$(msg 'type(2, "hello\n")')" "typed
=0"
sleep .3; check "text arrived" "$(cat "$TMP/drop")" hello

msg 'read(1, region)' >"$TMP/out" & job=$!
sleep .5; shot selecting
check "busy" "$(msg 'calc(1)')" "the focused cell is still running a command
=1"
region 716 80 940 118; wait $job; shot region-read
check "region of a cell" "$(cat "$TMP/out")" "The quick brown fox
=0"
msg 'read(1, region)' >"$TMP/out" & job=$!
sleep .4; input k:Escape; wait $job
check "Escape" "$(cat "$TMP/out")" "cancelled
=0"
# nobody waits for the end
timeout .5 "$OUT/build/hud-msg" cell '!(sleep 1; echo x)'; sleep 1
check "asker gone" "$(msg 'calc(1)')" "1
=0"

# with prompts, and the region across both windows
input a:t s:300; cmd 'capture(region)'; shot screen-region
region 600 200 800 300; sleep 1; shot screen-region-copied
check "region of the screen" "$(clip)" 200,100
check "without the selection" "$(color 5 5)" 242424
cmd capture; sleep 1; shot screen-copied
check "whole screen" "$(clip)" 1280,720
cp "$TMP/clip.png" "$OUT/$T-90-clipboard.png"
input a:o s:500; region 600 200 700 240; sleep 1
check "from a binding" "$(clip)" 100,40
cmd 'capture(region)'; input k:Escape s:100; shot cancelled
check "nothing saved" "$(ls "$HOME" | grep -c png)" 0
check "closed by a command" "$(msg exit)" "closed
=0"
finish
