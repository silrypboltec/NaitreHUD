# No CPU time is used while nothing happens.
. "$(dirname "$0")/../lib.sh"
start "!:=animation.enable=on=:!" "!:=prompt.titlebar=on=:!"
term "sleep 100"; input a:t s:300 a:n s:300; cmd "launch(!(fish))"; sleep 1.5
input a:n s:300; cmd "launch(!(foot -c /dev/null sleep 50))"; sleep 1; input a:j s:500 a:j; sleep 2; shot idle
first=$(ticks) last=$first used=
for i in $(seq 8); do sleep 1; now=$(ticks); used="$used $((now - last))"; last=$now; done
check "at most 2 CPU ticks in 8 s (each second:$used)" "$((last - first <= 2))" 1
finish
