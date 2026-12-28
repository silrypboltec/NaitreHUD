# Nested tests

Runs a sanitizer build of naitre inside a headless `sway`, types and clicks in it, and takes screenshots. The running session is not touched. Needs Nix and a GPU supported by Mesa.

```sh
tests/nested/run.sh                 # all scenarios
tests/nested/run.sh recover links   # only these
HDR=1 tests/nested/run.sh           # with naitre-hdr, needs Vulkan
```

A scenario fails if naitre crashes, a sanitizer reports something, or a `check` does not match. **Drawing mistakes are not detected**: look at the screenshots too. Builds, logs and screenshots go to `~/.cache/naitre-nested/`, with one sheet per scenario in `<scenario>.png` and the single pictures next to it.

| Variable | Meaning |
|---|---|
| `JOBS` | Scenarios at a time, default 6. Lower it if things fail only when run together |
| `NESTED_GPU` | Render node, default `/dev/dri/renderD128`. On machines with an NVIDIA card this has to be the other one |
| `NESTED_OUT` | Output directory |

## Writing a scenario

Add `scenarios/<name>.sh`:

```sh
# What it covers.
LAYOUT=infinite                       # optional, default tile
. "$(dirname "$0")/../lib.sh"
start "!:=prompt.titlebar=on=:!"      # config lines added to base.AKUTEN
term "seq 100; sleep 100"             # a terminal window
input a:t s:300                       # Alt+t, wait 300 ms; see input.c
cmd 'calc(1+2)'; shot result          # run a cell command, screenshot
input m:4 k:c m:0 s:200
check "copied" "$(wl-paste -n)" 3     # what, got, wanted
finish
```

- `"$(block keys "Alt + r -> reload")"` as an argument of `start` adds a block.
- `ZOOM=1` uses a build whose infinite layout starts at 0.5x, because pinch gestures cannot be simulated.
- The screen is 1280x720. Click positions depend on the layout and the `monospace` font, so check them on a screenshot first.
- For bugs that depend on timing, run the scenario several times.
