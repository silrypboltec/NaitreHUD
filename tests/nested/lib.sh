# Sourced by the scenarios, which run.sh starts.
: "${NESTED_OUT:?use tests/nested/run.sh}"
OUT=$NESTED_OUT
T=$(basename "$0" .sh)
FAILED=0 SHOTS=0 APPS=
FOOT="foot -c /dev/null -o font=monospace:size=11"

# a runtime directory and home of its own, away from the user's session
ID=$T-$$
TMP=/tmp/naitre-nested-$ID
mkdir -m 700 "$TMP" || exit 1
# (fish would otherwise spend a while filling this directory)
mkdir -p "$TMP/home/.cache/fish/generated_completions" "$OUT/fontconfig"
ln -s "$OUT/fontconfig" "$TMP/home/.cache/fontconfig" # slow to create
export XDG_RUNTIME_DIR=$TMP HOME=$TMP/home SHELL=/bin/sh
unset DISPLAY WAYLAND_DISPLAY SWAYSOCK DBUS_SESSION_BUS_ADDRESS XDG_CONFIG_HOME XDG_CACHE_HOME
unset GBM_BACKEND __GLX_VENDOR_LIBRARY_NAME LIBVA_DRIVER_NAME EGL_PLATFORM
export __EGL_VENDOR_LIBRARY_FILENAMES=$NESTED_MESA/share/glvnd/egl_vendor.d/50_mesa.json
VK_DRIVER_FILES=$(printf %s: "$NESTED_MESA"/share/vulkan/icd.d/*.json)
export VK_DRIVER_FILES
export LIBGL_DRIVERS_PATH=$NESTED_MESA/lib/dri GBM_BACKENDS_PATH=$NESTED_MESA/lib/gbm
# on a machine with several GPUs, pick one that Mesa supports
export WLR_RENDER_DRM_DEVICE=${NESTED_GPU:-/dev/dri/renderD128}
export ASAN_OPTIONS=detect_leaks=0:protect_shadow_gap=0:log_path=$OUT/$T.asan
# results of the last run
rm -f "${OUT:?}/${T:?}".asan.* "${OUT:?}/${T:?}"-[0-9][0-9]-*.png "${OUT:?}/${T:?}.png"

socket_other_than() { # waits for a Wayland socket that is not $1
	local i s
	for i in $(seq 100); do
		for s in "$XDG_RUNTIME_DIR"/wayland-*; do
			s=${s##*/}
			case $s in *.lock | "$1" | 'wayland-*') ;; *) echo "$s"; return ;; esac
		done
		sleep .1
	done
	echo "no compositor socket" >&2
	return 1
}

# start [<config line>...]: LAYOUT (tile) and ZOOM (unset) are read as well. With
# AKUTEN=1 the lines are those of a config.AKUTEN, which includes base.conf.
start() {
	{
		cat "$(dirname "$0")/../base.conf"
		echo "tagrule=id:1,layout_name:${LAYOUT:-tile}"
		[ -n "${AKUTEN:-}" ] || printf '%s\n' "$@"
	} >"$TMP/naitre.conf"
	local config="-c $TMP/naitre.conf"
	if [ -n "${AKUTEN:-}" ]; then
		config=
		mkdir -p "$HOME/.config/naitre"
		touch "$HOME/.config/naitre/akuma.enable"
		printf '%s\n' "!:.include=$TMP/naitre.conf.:!" "$@" >"$HOME/.config/naitre/config.AKUTEN"
	fi
	printf 'output HEADLESS-1 resolution 1280x720\ndefault_border none\n' >"$TMP/sway.conf"

	WLR_BACKENDS=headless WLR_LIBINPUT_NO_DEVICES=1 sway -c "$TMP/sway.conf" >"$OUT/$T.sway.log" 2>&1 &
	SWAY=$!
	local parent
	parent=$(socket_other_than none) || exit 1
	WAYLAND_DISPLAY=$parent "$OUT/input" m:0 s:1000000 & # gives sway a keyboard
	KEYBOARD=$!
	sleep .4
	WAYLAND_DISPLAY=$parent WLR_BACKENDS=wayland "$OUT/build${HDR:+-hdr}${ZOOM:+-zoom}/naitre${HDR:+-hdr}" \
		-d $config >"$OUT/$T.log" 2>&1 &
	NAITRE=$!
	WAYLAND_DISPLAY=$(socket_other_than "$parent") || exit 1
	export WAYLAND_DISPLAY
	sleep 1
}

input() { "$OUT/input" "$@"; }         # see input.c
cmd() { input "t:$1" k:Return s:250; } # runs a cell command
click() { input move "$1" "$2" move "$(($1 + 1))" "$2" down up; }
term() { $FOOT sh -c "$1" >/dev/null 2>&1 & APPS="$APPS $!"; sleep .7; }
xdisplay() { grep -oE 'Xwayland on :[0-9]+' "$OUT/$T.log" | grep -oE ':[0-9]+'; }
shot() { SHOTS=$((SHOTS + 1)); timeout 5 grim "$OUT/$T-$(printf %02d $SHOTS)-$1.png"; }
pixel() { grim -g "$1,$2 1x1" -t ppm - | tail -c 3 | od -An -tx1 | tr -d ' \n'; } # rrggbb
ticks() { awk '{print $14 + $15}' "/proc/$NAITRE/stat"; }                        # CPU time
running() { pgrep -fc -- "$1" || true; } # processes with this command line

check() { # <what> <got> <wanted>
	if [ "$2" = "$3" ]; then
		echo "ok: $1"
	else
		echo "FAILED: $1"; echo "  got:    $2"; echo "  wanted: $3"
		FAILED=1
	fi
}

finish() {
	kill -0 "$NAITRE" 2>/dev/null || { echo "FAILED: naitre crashed"; FAILED=1; }
	exit $FAILED
}

cleanup() {
	local status=$?
	trap - EXIT
	kill $APPS ${NAITRE:-} 2>/dev/null
	sleep .3
	kill ${KEYBOARD:-} ${SWAY:-} 2>/dev/null
	wait 2>/dev/null
	if ls "$OUT/$T".asan.* >/dev/null 2>&1; then
		head -40 "$OUT/$T".asan.*; status=1
	fi
	! grep -m5 "runtime error" "$OUT/$T.log" || status=1
	# all screenshots on one sheet
	[ $SHOTS = 0 ] || ffmpeg -y -v error -pattern_type glob -i "$OUT/$T-[0-9][0-9]-*.png" \
		-vf "scale=960:-1,tile=2x$(((SHOTS + 1) / 2)):padding=6" -frames:v 1 "$OUT/$T.png"
	rm -rf "/tmp/naitre-nested-${ID:?}" # TMP, made above
	exit $status
}
trap cleanup EXIT
trap 'exit 1' INT TERM
