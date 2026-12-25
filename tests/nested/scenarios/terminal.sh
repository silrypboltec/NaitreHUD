# Interactive programs in a terminal block: fish, vim, a question.
. "$(dirname "$0")/../lib.sh"
start
input a:n s:300; cmd "launch(!(fish))"; sleep 1.5; shot fish
input "t:echo \$fish_pid > $TMP/fish" k:Return s:500
check "fish runs" "$(cat "/proc/$(cat "$TMP/fish")/comm")" fish
input a:t s:200 "t:calc(2*3)" k:Return s:300; shot command-in-its-prompt
input k:Escape k:Escape s:200 "t:vim -u NONE $TMP/note" k:Return s:900 "t:ihello" s:200; shot vim
input k:Escape t::wq k:Return s:400; check "vim saved" "$(cat "$TMP/note")" hello
input t:exit k:Return s:700; shot exited
term "sleep 60"; input a:t a:t s:300
cmd "launch(!(sh -c 'read -p \"name? \" x; echo \$x > $TMP/name; sleep 1'))"; sleep .8; shot question
input t:bob k:Return s:300; check "answered" "$(cat "$TMP/name")" bob
finish
