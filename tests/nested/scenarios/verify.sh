# hud-msg verify and hud-msg get all-layers.
AKUTEN=1
. "$(dirname "$0")/../lib.sh"
F=$HOME/.config/naitre/config.AKUTEN
printf '%s\n' "# a comment" "" "  # another" "borderpx=2" "cursor_theme=" \
	"windowrule=isfloating:1,app_id:x" "bogus" "nonsense=1" \
	"source=$TMP/missing.conf" >"$TMP/old.conf"
start "!:.include=$TMP/old.conf.:!" "!:=border.with=2=:!" \
	"!:< k:keys" "  Alt + r -> reload" "  Alt + l -> layout grid" \
	"  Alt + v -> virtual monitor new" \
	"  Alt + 1..9 -> workspace 1..9" "  Super +" "  x -> set border.width 3" ">:!" \
	"!:< l:workspaces" "  2..7 -> layout=scroller" "  8 -> layout=vertical_scroller" \
	"  9 -> layout=infinite" ">:!"
export NAITRE_INSTANCE_SIGNATURE=$TMP/naitre-$NAITRE.sock
msg() { timeout 10 "$OUT/build/hud-msg" "$@" 2>/dev/null; echo "=$?"; }
check "errors" "$(msg verify)" "Loaded $F
Loaded $TMP/naitre.conf
Loaded $TMP/old.conf
Error: $TMP/old.conf:6: Unknown windowrule option: app_id
Error: $TMP/old.conf:7: Not a comment and not key=value: bogus
Error: $TMP/old.conf:8: Unknown key: nonsense
Error: $TMP/old.conf:9: Cannot open $TMP/missing.conf: No such file or directory
Error: $F:3: unknown option border.with
Error: $F:9: expected -> in \"Super +\"
6 errors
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
printf '%s\n' "!:.include=$TMP/naitre.conf.:!" "!:< k:keys" "  Alt + r -> reload" ">:!" >"$F"
input a:r s:500
check "mistakes removed" "$(msg verify)" "Loaded $F
Loaded $TMP/naitre.conf
No errors
=0"
finish
