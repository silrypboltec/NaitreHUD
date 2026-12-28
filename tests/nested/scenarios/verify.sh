# hud-msg verify and hud-msg get all-layers.
. "$(dirname "$0")/../lib.sh"
F=$HOME/.config/naitre/config.AKUTEN
printf '%s\n' "# a note" "" "!:=border.width=2=:!" "!:=cursor.theme==:!" \
	"!:< old:windows" "  app_id=x -> float" "  bogus" ">:!" "!:=nonsense=1" \
	"!:.include=$TMP/missing.AKUTEN, $TMP/old.conf.:!" >"$TMP/more.AKUTEN"
start "!:.include=$TMP/more.AKUTEN.:!" "!:=border.with=2=:!" \
	"!:< k:keys" "  Alt + r -> reload" "  Alt + l -> layout grid" \
	"  Alt + v -> virtual monitor new" \
	"  Alt + 1..9 -> workspace 1..9" "  Super +" "  x -> set border.width 3" ">:!" \
	"!:< l:workspaces" "  2..7 -> layout=scroller" "  8 -> layout=vertical_scroller" \
	"  9 -> layout=infinite" ">:!"
export NAITRE_INSTANCE_SIGNATURE=$TMP/naitre-$NAITRE.sock
msg() { timeout 10 "$OUT/build/hud-msg" "$@" 2>/dev/null; echo "=$?"; }
check "errors" "$(msg verify)" "Loaded $F
Loaded $TMP/base.AKUTEN
Loaded $TMP/more.AKUTEN
Error: $TMP/more.AKUTEN:9: expected !:=name=value=:!: !:=nonsense=1
Error: $TMP/more.AKUTEN:10: cannot read $TMP/missing.AKUTEN
Error: $TMP/more.AKUTEN:10: $TMP/old.conf is not an .AKUTEN file
Error: $F:3: unknown option border.with
Error: $TMP/more.AKUTEN:6: \"app_id\" is not known here
Error: $TMP/more.AKUTEN:7: expected -> in \"bogus\"
Error: $F:9: expected -> in \"Super +\"
7 errors
=1"
check "layouts" "$(msg get all-layers)" ";; AKUTEN 1
!:< layouts:workspaces
  1    -> T
  2..7 -> S
  8    -> VS
  9    -> INF
>:!
=0"
input a:3 s:200 a:l s:200
check "a changed layout splits the range" "$(msg get all-layers)" ";; AKUTEN 1
!:< layouts:workspaces
  1    -> T
  2    -> S
  3    -> G
  4..7 -> S
  8    -> VS
  9    -> INF
>:!
=0"
input a:v s:500
check "a block for each monitor" "$(msg get all-layers | grep -c '^!:< layouts_[A-Za-z0-9_]*:workspaces$')" 2
printf '%s\n' "!:.include=$TMP/base.AKUTEN.:!" "!:< k:keys" "  Alt + r -> reload" ">:!" >"$F"
input a:r s:500
check "mistakes removed" "$(msg verify)" "Loaded $F
Loaded $TMP/base.AKUTEN
No errors
=0"
finish
