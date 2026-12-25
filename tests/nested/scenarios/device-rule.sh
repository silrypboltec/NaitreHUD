# Parsing of devicerule, and freeing the rules on reload. There are no libinput
# devices here, so whether a device gets its speed has to be tried by hand.
. "$(dirname "$0")/../lib.sh"
start "accel_profile=flat" \
	"devicerule=name:TPPS/2 IBM TrackPoint,accel_profile:flat,accel_speed:-0.4" \
	"devicerule=name:a,name:MX Master,accel_speed:7" \
	"devicerule=accel_speed:1" \
	"devicerule=name:,accel_speed:1" \
	"devicerule=name:x,accel_profile:fast,sped:1" \
	"bind=Alt,r,reload_config"
errors() { grep -c "$1" "$OUT/$T.log"; }
check "rules without a name" "$(errors 'devicerule without a name')" 2
check "unknown profile" "$(errors 'Unknown accel_profile: ')" 1
check "unknown option" "$(errors 'Unknown devicerule option: sped')" 1
input a:r s:300 a:r s:300
check "reloaded twice" "$(errors 'devicerule without a name')" 6
finish
