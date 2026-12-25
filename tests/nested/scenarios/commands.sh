# Shell commands: errors, stopping, limits, nothing left running.
. "$(dirname "$0")/../lib.sh"
start
term "sleep 100"; input a:t s:300
cmd 'calc((1*10)*(2.5*4))'; shot calc
cmd 1/0; shot error
cmd '!(nosuchcmd)'; sleep .4; shot missing
cmd 'pipe(!(yes hello), !(head -3))'; sleep .5; shot pipe
cmd '!(sleep 4711)'; check "command runs" "$(running '^sleep 4711')" 1
input k:Escape s:300; check "Escape stops it" "$(running '^sleep 4711')" 0
cmd 'launch(!(nosuchprog))'; sleep .3; shot launch-missing
finish
