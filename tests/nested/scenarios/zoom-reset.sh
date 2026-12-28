# canvas zoom reset: from 0.5x back to 1x.
ZOOM=1 LAYOUT=infinite
. "$(dirname "$0")/../lib.sh"
start "$(block keys "Alt + r -> canvas zoom reset")"
term "printf '\033[41m'; clear; sleep 100"
# inside the window at 1x only
check "outside the small window" "$(pixel 350 200)" 9a9a60; shot small
input a:r s:400; shot reset
check "inside the full size window" "$([ "$(pixel 350 200)" != 9a9a60 ] && echo yes)" yes
finish
