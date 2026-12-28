#!/usr/bin/env bash
# Runs naitre in a headless sway and operates it. See README.md.
#   tests/nested/run.sh                 all scenarios
#   tests/nested/run.sh recover links   only these
#   JOBS=2 tests/nested/run.sh          fewer at a time (default 6)
#   HDR=1 tests/nested/run.sh           with naitre-hdr instead of naitre
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)

if [ -z "${NESTED_MESA:-}" ]; then
	# tools and GPU drivers of the same nixpkgs the compositor is built with
	NESTED_MESA=$(nix build --inputs-from "$ROOT" nixpkgs#mesa --no-link --print-out-paths | tail -1)
	export NESTED_MESA
	exec nix shell --inputs-from "$ROOT" \
		nixpkgs#{sway-unwrapped,foot,grim,xterm,figlet,ffmpeg-headless,wl-clipboard,fish,vim,python3} \
		-c "$HERE/run.sh" "$@"
fi

export NESTED_OUT=${NESTED_OUT:-${XDG_CACHE_HOME:-$HOME/.cache}/naitre-nested}
mkdir -p "$NESTED_OUT"

names=("$@")
[ $# -gt 0 ] || for f in "$HERE"/scenarios/*.sh; do names+=("$(basename "$f" .sh)"); done
zoom= hdr=${HDR:-}
for n in "${names[@]}"; do
	f=$HERE/scenarios/$n.sh
	[ -f "$f" ] || { echo "no scenario named $n" >&2; exit 2; }
	! grep -q '^ZOOM=' "$f" || zoom=1
	[ "$n" != hdr ] || hdr=1
done

# There is no virtual pinch gesture, so zoom is tested with a copy of the
# source that starts at 0.5x.
if [ -n "$zoom" ]; then
	mkdir -p "$NESTED_OUT/zoom-src"
	for f in meson.build meson_options.txt src protocols hud-msg tests assets config.AKUTEN naitre.desktop; do
		cp -r --preserve=timestamps -T "$ROOT/$f" "$NESTED_OUT/zoom-src/$f"
	done
	inf=$NESTED_OUT/zoom-src/src/layout/infinite.h
	sed -i 's/return z > 0 ? z : 1\.0;/return z > 0 ? z : 0.5;/' "$inf"
	grep -q 'z : 0\.5;' "$inf" || { echo "infinite_zoom_of changed: fix the sed in run.sh" >&2; exit 2; }
fi

echo "building..."
export HERE ROOT zoom hdr
compile() { # <source> <build directory>
	[ -f "$2/build.ninja" ] || eval "meson setup \"$2\" \"$1\" $mesonFlags -Db_sanitize=address,undefined -Db_lundef=false"
	ninja -C "$2"
}
export -f compile
nix develop "$ROOT" -c bash -eu -c '
	compile "$ROOT" "$NESTED_OUT/build"
	[ -z "$zoom" ] || compile "$NESTED_OUT/zoom-src" "$NESTED_OUT/build-zoom"
	cd "$NESTED_OUT"
	if [ ! -x input ] || [ "$HERE/input.c" -nt input ]; then
		for p in virtual-keyboard:virtual-keyboard-unstable-v1 virtual-pointer:wlr-virtual-pointer-unstable-v1; do
			wayland-scanner client-header "$HERE/${p#*:}.xml" "${p%%:*}.h"
			wayland-scanner private-code "$HERE/${p#*:}.xml" "${p%%:*}.c"
		done
		cc -Wall -I. -o input "$HERE/input.c" virtual-keyboard.c virtual-pointer.c \
			$(pkg-config --cflags --libs wayland-client xkbcommon)
	fi
' >"$NESTED_OUT/build.log" 2>&1 || { tail -30 "$NESTED_OUT/build.log"; exit 1; }
[ -z "$hdr" ] || nix develop "$ROOT#hdr" -c bash -eu -c '
	compile "$ROOT" "$NESTED_OUT/build-hdr"
	[ -z "$zoom" ] || compile "$NESTED_OUT/zoom-src" "$NESTED_OUT/build-hdr-zoom"
' >"$NESTED_OUT/build-hdr.log" 2>&1 || { tail -30 "$NESTED_OUT/build-hdr.log"; exit 1; }

one() {
	if timeout 90 bash "$HERE/scenarios/$1.sh" >"$NESTED_OUT/$1.out" 2>&1; then
		echo "ok    $1"
	else
		echo "FAIL  $1"
		sed 's/^/      /' "$NESTED_OUT/$1.out" | tail -40
		return 1
	fi
}
export -f one
status=0
printf '%s\n' "${names[@]}" | xargs -P "${JOBS:-6}" -I{} bash -c 'one {}' || status=1
echo "screenshots: $NESTED_OUT/<scenario>.png"
exit $status
