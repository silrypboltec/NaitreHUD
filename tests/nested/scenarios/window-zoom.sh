# zoom(...): scaling the contents of one window.
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!"
size() { rm -f "$TMP/size"; input a:t "t:stty size >$TMP/size" k:Return s:400 a:t s:200; cat "$TMP/size"; }
term 'sleep 100'
$FOOT sh >/dev/null 2>&1 & APPS="$APPS $!"; sleep .8
input a:t s:300; shot before
read -r rows cols <<<"$(size)"
cmd 'zoom(2)'; sleep .4; shot double
read -r rows2 cols2 <<<"$(size)"
check "half the columns at 2x" "$((cols2 >= cols / 2 - 1 && cols2 <= cols / 2 + 1))" 1
cmd 'zoom(0.5)'; sleep .4; shot half
cmd 'zoom(1.15)'; sleep .4; shot 1.15
cmd 'zoom(4)'; shot refused
cmd 'zoom(1)'; sleep .4; shot normal
check "same size again at 1x" "$(size)" "$rows $cols"

# the program has to see clicks where they are drawn, also far to the right
$FOOT sh -c "printf '\033[?1000h\033[?1006h'; stty raw -echo; cat >$TMP/mouse" >/dev/null 2>&1 & APPS="$APPS $!"; sleep .8
column() { : >"$TMP/mouse"; click 600 400; sleep .3; tr -d '\033' <"$TMP/mouse" | sed 's/^[^;]*;\([0-9]*\);.*/\1/;q'; }
input m:8 m:0 s:100 # without a key event first, foot reports no clicks here
one=$(column)
input a:t a:t s:200; cmd 'zoom(2)'; sleep .4
two=$(column)
check "clicked column $one at 1x is $two at 2x" "$((two >= one / 2 && two <= one / 2 + 1))" 1
finish
