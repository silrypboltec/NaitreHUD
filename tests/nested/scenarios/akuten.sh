# config.AKUTEN: keys, options, modes, reloading, and falling back to config.conf.
AKUTEN=1
. "$(dirname "$0")/../lib.sh"
F=$HOME/.config/naitre/config.AKUTEN
echo "exec-once=echo from conf >> $TMP/once" >"$TMP/session.conf"
start "!:=color.focused=#112233=:!" \
	"!:.include=$TMP/session.conf.:!" \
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
check "exec-once of an included .conf" "$(cat "$TMP/once")" "from conf"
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
check "function decides on reload" "$(grep -c flagged "$TMP/out")" 1
check "output on reload" "$(grep -c 'function wide failed' "$OUT/$T.log")" 0
input a:r s:300 a:r s:300

# without the marker of Home Manager, config.conf counts
{ cat "$TMP/naitre.conf"; printf "%s\n" focuscolor=0xabcdefff borderpx=10 gappov=10; echo "bind=Alt,r,reload_config"; } >"$HOME/.config/naitre/config.conf"
rm "$HOME/.config/naitre/akuma.enable"
input a:r s:500
check "config.conf without akuma.enable" "$(pixel 640 15)" abcdef
touch "$HOME/.config/naitre/akuma.enable"
input a:r s:500
check "and back" "$(pixel 640 15)" 778899
finish
