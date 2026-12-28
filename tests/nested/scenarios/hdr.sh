# system.hdr starts naitre-hdr, or naitre without HDR if that is missing or has no
# Vulkan. The screen in here cannot show HDR, so this never sees its colors.
. "$(dirname "$0")/../lib.sh"
unset HDR # start naitre itself
again() { # <config line>: another start of naitre
	kill $APPS "$NAITRE" $KEYBOARD $SWAY; wait $NAITRE $SWAY 2>/dev/null
	APPS= ; sleep .3
	rm -f "$TMP/env"
	start "$@" "$(block startup "env >$TMP/env")"
}
program() { cat "/proc/$NAITRE/comm"; }
leaked() { sleep .5; grep -c '^NAITRE_.*HDR' "$TMP/env"; } # to the programs it starts

start "!:=system.hdr=on=:!"
check "not installed" "$(program)" naitre
check "says why" "$(grep -c 'cannot run naitre-hdr' "$OUT/$T.log")" 1

PATH=$OUT/build-hdr:$PATH
again "!:=system.hdr=off=:!"
check "off" "$(program)" naitre

VK_DRIVER_FILES=/nonexistent again "!:=system.hdr=on=:!"
check "no Vulkan" "$(program)" naitre
check "says why" "$(grep -c 'no Vulkan renderer' "$OUT/$T.log")" 1
check "no variables left" "$(leaked)" 0

again "!:=system.hdr=on=:!"
check "on" "$(program)" naitre-hdr
check "renderer" "$(grep -c 'The vulkan renderer is only experimental\|Creating vulkan renderer' "$OUT/$T.log" | grep -c '[1-9]')" 1
check "screen without HDR" "$(grep -c 'hdr: not supported by output' "$OUT/$T.log" | grep -c '[1-9]')" 1
check "no variables left" "$(leaked)" 0
term "seq 100; sleep 100"; term "seq 100; sleep 100"
shot windows
finish
