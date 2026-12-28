# config.AKUTEN: keys, options, modes, reloading, and what Home Manager adds.
. "$(dirname "$0")/../lib.sh"
F=$HOME/.config/naitre/config.AKUTEN
mkdir -p "$HOME/.config/naitre"
printf '%s\n' "!:=color.focused=#ffffff=:!" "$(block startup "echo once >> $TMP/hm")" \
	"$(block reload "echo again >> $TMP/hm")" >"$HOME/.config/naitre/home-manager.AKUTEN"
start "!:=color.focused=#112233=:!" \
	"!:=border.width=10=:! !:=gaps.outer.vertical=10=:!" "!:=out=$TMP/out=:!" \
	"!:< a:startup" "  echo started, once >> \$out" ">:!" \
	"!:< b:keys" \
	"  Alt + p      -> run printf '%s,' a b | tee -a \$out" \
	"  Alt + 1..2   -> run echo key 1..2 >> \$out" \
	"  Alt + s      -> set color.focused #445566" \
	"  Alt + e      -> mode extra" \
	"  Alt + R      -> reload" ">:!" \
	"!:< c:keys.extra" "  k -> run echo mode >> \$out" "  Escape -> mode default" ">:!" \
	"!:=mistake.here=1=:!" \
	"!:< once:sh" "  if [ ! -e \$out.flag ]; then" "    touch \$out.flag; echo flagged >> \$out" \
	"    exec sleep 1000" "  fi" ">:!" \
	"!:< r:reload" "  !:=once=:!" ">:!" \
	"!:< wide:sh" "  echo 10" ">:!" "!:=gaps.outer.horizontal=\$wide=:!"
last() { tail -n "${1:-1}" "$TMP/out"; }
check "startup" "$(grep -c "started, once" "$TMP/out")" 1
check "function at the start" "$(grep -c flagged "$TMP/out")" 1
check "commands of Home Manager" "$(sort "$TMP/hm" | tr '\n' ' ')" "again once "
term "sleep 100"
check "border" "$(pixel 640 15)" 112233
check "mistake with file and line" "$(grep -c 'config.AKUTEN:[0-9]*: unknown option mistake.here' "$OUT/$T.log")" 1
input k:k s:200 a:e s:100 k:k s:200 k:Escape s:100 k:k s:200
check "keys of a mode" "$(grep -c mode "$TMP/out")" 1
input a:2 s:200
check "range" "$(last)" "key 2"
input a:p s:200
check "command with comma and pipe" "$(last)" "a,b,"
input a:s s:300
check "set" "$(pixel 640 15)" 445566
sed -i 's/#112233/#778899/' "$F"
input a:r s:500
check "reload" "$(pixel 640 15)" 778899
check "startup only once" "$(grep -c started "$TMP/out")" 1
# at the start, for the action set, and for reload
check "commands of Home Manager on reload" "$(sort "$TMP/hm" | tr '\n' ' ')" "again again again once "
check "function decides on reload" "$(grep -c flagged "$TMP/out")" 1
check "output on reload" "$(grep -c 'function wide failed' "$OUT/$T.log")" 0
input a:r s:300 a:r s:300
finish
