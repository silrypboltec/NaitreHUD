# NaitreHUD

Wayland compositor in C: a fork of MangoWC (itself based on dwl), on wlroots 0.19 and scenefx 0.4 (`naitre-hdr`: wlroots 0.20 without scenefx). What this fork adds: vertical stacking in the scroller layout, the infinite canvas layout, capture shielding, cell prompts (after Arcan's Pipeworld), and a second configuration format, `config.AKUTEN`. User-facing behaviour is described in `README.md` under "New Features"; read the matching section before changing a feature.

## Build and test

```sh
nix build .#naitre --no-link          # full build, as users get it
nix develop -c sh -c 'meson setup /tmp/naitre-build . $mesonFlags -Db_sanitize=address,undefined -Db_lundef=false && ninja -C /tmp/naitre-build && meson test -C /tmp/naitre-build'
```

- The flake only sees files git knows. After creating a file, run `git add -N <file>`, or the Nix build fails with a missing include.
- `meson test` runs `tests/cell-eval.c` (the command parser) and `tests/akuten.c` (`config.AKUTEN` against `config.conf`). Everything else is covered by `tests/nested/run.sh`, see "Testing a change".
- Faster while working on the parsers, once `tests/nested/run.sh` has created its build directory: `nix develop -c sh -c 'ninja -C ~/.cache/naitre-nested/build akuten-test && meson test --no-rebuild -C ~/.cache/naitre-nested/build'`. `nix build` does not run the tests.
- Do not use `scripts/build.sh`: it deletes `build/`. Do not run `clang-format`: there is no `.clang-format`, so it would restyle every file.
- A new library goes into `meson.build`, `nix/default.nix` and `nix/naitre-hdr.nix`.

## Structure

**Single translation unit.** `src/naitre.c` includes nearly all `.h` files, and those contain the code itself. So:
- Include order matters. Functions used before their file is included need a forward declaration (near the top of `naitre.c`, or in `cell.h` for cell code).
- `static` names are shared by all of these files. Prefix them (`cell_`, `infinite_`).
- One changed header rebuilds everything.

| Path | Contents |
|---|---|
| `src/naitre.c` | `Client`, `Monitor`, event handlers, `rendermon`, `applyrules`, `keypress`, `main` |
| `src/animation/client.h` | `resize`, `apply_border`, shadows, clipping, animation steps |
| `src/client/client.h` | Wrappers hiding the difference between xdg and X11 windows |
| `src/client/scale.h` | Draws the surfaces of zoomed windows, see "Scaled windows" |
| `src/layout/` | Layouts; `arrange.h` decides who is visible and calls them |
| `src/config/` | `preset.h` defaults, `parse_config.h` parser, `akuten.h` second format |
| `src/dispatch/` | Actions that can be bound to keys |
| `src/ext-protocol/` | Protocols, JSON IPC socket, `capture-shield.h` |
| `src/cell/` | Cell prompts, see below |
| `src/hdr/` | The HDR build, see "HDR" |
| `hud-msg/` | IPC command line client, also installed as `mmsg` |
| `nix/` | Package, NixOS module, Home Manager module (`hm-modules.nix`) |
| `tests/` | Unit tests, and `nested/` for everything on screen |

User documentation: [README.md](README.md) (features, installation), [AKUTEN.md](AKUTEN.md) (the whole `config.AKUTEN` format). Examples that also serve as test data: [config.conf](config.conf), [config.AKUTEN](config.AKUTEN).

Config is read from the first of: the file given with `-c` (always in the classic format), `~/.config/naitre/config.AKUTEN` if it is switched on, `~/.config/naitre/config.conf`, `/etc/naitre/config.conf`. `config.conf` in the repo is the default that gets installed. `parse_config` in `parse_config.h` decides this at the start and again on every reload.

### Adding a config option
1. Default in `preset.h`.
2. In `parse_config.h`: a field in `Config`, the key in `parse_option`, the clamp in `override_config`, the default in `set_value_default`. Missing one of the last two silently ignores the setting or breaks reloading.
3. `akuten.h`: a line in `akuten_options` (or the table of the rule).
4. `config.conf`, `config.AKUTEN`, `AKUTEN.md` (name and default) and `README.md`.

### Adding a bindable action
Declare it in `bind_declare.h`, define it in `bind_define.h` (or its feature's file), and add the name to `parse_func_name` in `parse_config.h` and to `akuten_actions` in `akuten.h` and to `AKUTEN.md`.

### The classic parser: things to know
- Leave its behaviour alone: `config.conf` has to keep working as it is. New syntax belongs in `akuten.h`.
- Report mistakes with `config_error`, never with `fprintf`: it adds file and line, and keeps the message for `hud-msg verify`.
- `monitorrule` takes 11 values by position, not `name:value` pairs as the other rules do.
- Every key binding that matches runs, not only the first. Two lines with the same key are allowed.
- `setoption` appends `,0,0,0` to the value, so a parser of text values has to stop at the first comma, as `parse_accel_profile` does.
- `rootcolor`, `xwayland_persistence`, `syncobj_enable` and `hdr` only apply at the start. Do not test reloading with them.
- `devicerule` (`accel_profile`, `accel_speed`) is applied in `configure_pointer`. The name is a regular expression, and the last matching rule wins.

### `config.AKUTEN`
The second format, with the syntax of Akuma Tenshi. It is read if the file `~/.config/naitre/akuma.enable` exists, which the Home Manager option `akuma.enable` creates. If `config.AKUTEN` cannot be read, `config.conf` is used.

`akuten.h` only has syntax and names. Values go through `parse_option` and `parse_func_name` into the same `Config`, so nothing else in the compositor knows about the format. Keep it that way.

**How it works.** `akuten_parse_file` runs in two steps:
1. `akuten_read` collects all definitions of the file and its includes as `AkutenItem`s.
2. They are applied: options and included `.conf` files first, in their order, then the blocks, because monitors take defaults from the options. A later definition of the same name replaces an earlier one.

| Function | Does |
|---|---|
| `akuten_scan` | Finds `!:=` and `!:.` definitions in a line of text |
| `akuten_expand` | Inserts `$name` and `!:=name=:!`. An unknown `$name` stays, for the shell. With `keep`, functions stay references |
| `akuten_call` | The shell command that runs a function, see below |
| `akuten_output` | Runs a function while the config is read, and returns what it prints |
| `akuten_value` | Checks a value and converts it to the classic notation, by the type in the table |
| `akuten_action` | `move to workspace 3` to a function and its `Arg`. The longest name that fits wins |
| `akuten_block_line` | One line of a block, calls the function for its kind |
| `akuten_error` | Every message goes through it: file, line, `hud-msg verify`, and it counts for the tests |

**Functions.** A block of the kind `sh`, `python` or any program in `PATH` is an `AkutenFunction`. A reference that is all of a shell command becomes `akuten_call`, so it runs with the command and without a time limit. Everywhere else its output is inserted, which blocks the compositor for up to `AKUTEN_TIMEOUT`. The reference for the behaviour is the `akuten` program of Akuma. New places for shell commands go through `akuten_command`.

**Tables.** `akuten_options`, `akuten_window_matches`, `akuten_window_rules`, `akuten_layer_rules`, `akuten_workspace_rules`, `akuten_device_rules` and `akuten_actions` hold the new name, the classic name and the type. The letters for types are explained at `AkutenName` and `AkutenAction`. Settings of `monitors` are in `akuten_monitor`.

**Rules of the format**
- Options have a dot in their name, variables do not.
- Names are positive: `no_border_when_single` became `border.when.single`, with the type `!` that reverses the value.
- Names of blocks consist of letters, digits, `_` and `.`, no `-`. They have to be unique over all kinds: `basics:keys` and `basics:mouse` replace each other, with an error message.
- A mistake skips its line and is reported. It must never stop NaitreHUD from starting.
- `include` takes `.AKUTEN` files, and any other file is read as classic config, including its `exec-once=` lines.
- `canvas pan` and `canvas zoom` on the same scroll line are intended: two fingers pan, the wheel and a pinch zoom.

**`tests/akuten.c`** includes `naitre.c` and compares the `Config` of both formats. It fails if
- a name in `parse_config.h` is missing in the tables, or the other way round,
- `config.AKUTEN` and `config.conf` in the repo differ in options, keys, or the number of other entries. Change both together,
- `AKUTEN.md` lacks an option, action or window setting, has a wrong default, or an example with a mistake. Code blocks there without a language are examples; use `text` for anything else.

It does not check descriptions, defaults of animation types, or the tables for layers, workspaces, monitors and devices. A new pointer in `Config` has to be set to NULL in `test_examples`, because the rest is compared byte by byte. To check a converted config, compare the two `Config`s with the helpers of this file (`begin`, `same_key`, `same_action`).

### Home Manager module (`nix/hm-modules.nix`)
- `akuma.enable` creates `akuma.enable`. `akuma.settings` is the content of `config.AKUTEN`; if empty, users manage the file themselves.
- `config.AKUTEN` reads nothing from `settings`, `modularize` or `scripts.*` by itself. Users `include` the generated files: `exit.conf`, `pavucontrol.conf`, `vicinae-dmenu-run.conf`.
- `modularize.additional` ends up in `config.conf` and does not reach `config.AKUTEN`. Startup lines for both formats belong in a file of their own, included by both.
- `systemd.variables` and `systemd.extraCommands` are only used in `autostart.sh`, which is only written if `autostart_sh` is set. Nothing in this repo runs that script, so users have to start it, or a script of their own that starts `naitre-session.target`.
- To try module changes in a system before pushing: `nixos-rebuild ... --no-write-lock-file --override-input naitre git+file://<path to this repo>`. Only build it; switching the system is up to the user.

## Windows: things that break easily

- **Inset of the contents.** The surface sits at `bw` from the left and `bw + cell_bar(c)` from the top of `c->geom`; its height is `geom.height - 2 * bw - cell_bar(c)`. Any new code computing content size or position must include `cell_bar(c)`. `grep -rn 'cell_bar(' src` lists the existing places.
- **`c->bw` changes outside `resize`.** `apply_border` sets it to 0 or back for `no_border_when_single` with `smartgaps`, and then sends the client its size again. Keep that, or contents overlap the border by 2 px, only sometimes.
- **`c->geom` is the target, `c->animation.current` is what is on screen.** Draw from the latter.
- **Swallowing.** `c->swallowedby = p`: p comes back when c closes. `p->swallowing = c`: p is hidden by c. A hidden window is mapped but in neither `clients` nor `fstack`, so loops over those miss it, and its list links must not be removed twice.
- **X11 windows** report their geometry in screen coordinates; code that takes pixels from the surface has to zero the offset.
- `client_is_unmanaged(c)` windows (menus, tooltips) have no border, bar or prompt.

### HDR (`src/hdr/`)
- The same source is built twice. `naitre` never has HDR code. With `hdr=1` it replaces itself with `naitre-hdr` (`hdr_start`), which returns to `naitre` if there is no Vulkan (`hdr_give_up`).
- `naitre-hdr` is built with `-Dhdr=true`, which defines `NAITRE_HDR`, from the flake input `nixpkgs-hdr`. Never update `nixpkgs` for it: `nix flake update nixpkgs-hdr`.
- `effects.h` replaces the scenefx functions. New scenefx calls need a counterpart there, and `c->border` is a tree in this build: four rects, and pictures of the corners.
- `corners.h` rounds windows by replacing two functions of wlroots (`wlr_render_pass_add_texture`, `wlr_scene_buffer_set_opacity`) for the whole process. After updating `nixpkgs-hdr`, check that the scene still passes `&scene_buffer->opacity` as `alpha`, and compare the pictures of `corners` with those of the normal build.
- After changing shared code, build both: `nix build .#naitre-hdr --no-link`. Dev shell: `nix develop .#hdr`.
- wlroots only calculates the colors of an output if the image description is part of the state given to `wlr_scene_output_build_state`, see `hdr_commit`.

### Infinite layout
- All windows are floating and `c->geom` is in canvas coordinates. `infinite_apply_view` maps to the screen as the last step: `screen = canvas * zoom + camera offset`. The camera is kept per tag (`pertag->inf_cam`).
- Convert the pointer with `infinite_to_world` before comparing it with a `geom`. It does nothing in other layouts.
- Test new drawing code at a zoom other than 1.

### Scaled windows (`src/client/scale.h`)
- `c->ui_scale` is set by the `zoom` cell command. `client_view_scale(c)` is that times the zoom of the infinite layout: screen pixels per surface unit.
- `c->geom` stays in screen (or canvas) pixels. `client_set_size` divides by `ui_scale`; compare or convert client sizes with `client_logical`, pointer positions with `client_to_surface`.
- wlroots resets size, position and clip of a surface on every commit. `client_apply_scale` sets them again before each frame and in `xytonode`. Scene clips do not scale, `c->content_crop` replaces them.

## Cells (`src/cell/`)

A *cell* is a window or a standalone block (`cell->client == NULL`) with a number and a prompt.

| File | Contents |
|---|---|
| `cell.h` | `struct Cell`, state, lookup by number or id, `cell_bar` |
| `eval.h` | Parser, calculator, completion tables. No compositor state, so it can be unit tested; keep it that way |
| `run.h` | Runs commands; history |
| `prompt.h` | Keyboard input, the two bindable actions |
| `pointer.h` | Clicks, dragging, region selection, clipboard sources |
| `draw.h` | Painting with cairo/pango |
| `job.h` | Child processes: OCR, shell, paste, screenshots |
| `launch.h` | `launch()`: pty and libvterm terminal blocks |
| `keymap.h` | The action `keymap`: a block listing `config.bind_list`, which both parsers fill |
| `stow.h` | Windows replacing each other, `recover`, previews |
| `filter.h`, `link.h`, `type.h` | Colour filters (GLES2), links between cells, simulated typing |

**Running a command.** `cell_run` parses the input into a tree of `CellNode`. `cell_step` works from the leaves up and stops when a node needs a job; `cell_resume` continues with the job's output. A cell has at most one job. Never block the compositor: use the event loop as `job.h` does.

**Identity.** Users see *numbers*, which shift when a window closes. Store the stable *id* (`cell_client_id`, `cell_by_id`) and never a `Cell *` across events, because the cell may be gone by then.

**Keys.** `cell_key` runs in `keypress` after the user's bindings. `cell_active` says whether the prompt has the keys, and `cell_block_focus` is the focused block, or NULL for the focused window. `cell_key_target` combines them and leaves launchers and popups alone.

**Drawing.** Change state, then call `cell_changed(cell)`. `rendermon` repaints dirty cells through `cell_draw` and `cell_draw_blocks`. Idle CPU use is 0; do not request frames unconditionally. An animation must end at `progress >= 1`, never `== 1`: frames do not land on exact times.

**Title bar** (`cell_swallows_window=1`). The bar is not a separate node: the border rect gets a taller top edge and the prompt is painted on it, so colour, rounding and animation come from the border. The outer window size does not change. In fullscreen `cell_bar` is 0 and the floating prompt appears only while it has the keys. Call `cell_bars_changed()` when bars appear or disappear.

**Launching.** The program gets `NAITRE_LAUNCH=<id>` in its environment, which is how `cell_launched_in` (called from `applyrules`) finds the cell for a new window. If an already running instance opens the window, the program name is matched for 15 s instead. If the program turns out to be interactive, `cell_launch_show` opens it as an 80x24 terminal block.

**Replaced windows.** `cell->stowed` lists them; the last one returns first. They reuse the swallowing fields, so call `cell_relink(cell)` after every change to that list. A stale `swallowedby` already caused a use-after-free. The `Cell` moves to the new window (`cell_move_to`), keeping its number and links.

### Adding a cell command
1. `eval.h`: a value in `enum CellKind` (before `CELL_TYPE` if it gives text), parsing in `cell_parse_command`, and entries in the completion tables.
2. `run.h`: `cell_run_node`, and `cell_output` if it reports something.
3. `tests/cell-eval.c`: the `kinds` array has to match the enum order; add parse tests.
4. The command list in `README.md`.

## Testing a change

Bugs here show up on screen or as memory errors. `tests/nested/run.sh [scenario...]` runs an ASan/UBSan build in a headless compositor, away from the user's session, and takes about a minute and a half for everything. See `tests/nested/README.md`.

- It only notices crashes, sanitizer reports and explicit checks. Look at the screenshots in `~/.cache/naitre-nested/` for drawing mistakes.
- Add or extend a scenario with each new feature.
- `HDR=1 tests/nested/run.sh` runs them with `naitre-hdr`.
- `AKUTEN=1` before sourcing `lib.sh` makes the lines given to `start` those of a `config.AKUTEN`, see `scenarios/akuten.sh`.
- There are no libinput devices in there. `scenarios/device-rule.sh` only covers parsing and reloading; the effect on a mouse has to be tried by hand.

Cases that have broken before: `cell_swallows_window` 0 and 1; tile, scroller and infinite layout; zoom 0.5; fullscreen, maximized, floating; animations on; `no_border_when_single` with `smartgaps` 0 and 1; X11 windows (xterm); closing a window while it is hidden; terminal swallowing. For timing bugs, repeat the run several times.

## Known limits

- Terminal blocks: fixed 80x24, no mouse input for the program.
- Copying from a prompt or terminal takes the whole text, no partial selection.
- Previews of replaced windows are hidden while prompts are off.
- Splash screens and dialogs do not take over the cell they were launched from.
- Menus of X11 windows are neither scaled nor moved by `zoom` or the infinite zoom.
- HDR was never seen on a real HDR monitor, only that the colors sent to one are right.
- Per-device pointer settings were only checked with a stand-in for libinput.
- Not tested: cells with several monitors, `launch`/`recover` on minimized windows, `launch` with Brave, Discord or kitty. At zoom 0.5 some window corners looked square; whether cells cause that is unknown.

## Working in this repo

- Work happens on `bleeding`; `dev` is the default branch on GitHub. Commit only when asked.
- `CurrentMainSession.txt`, `AkutenAddonsSessionConversation.txt`, `.ua/` and the videos and example images in the root are the user's own files. Leave them alone and do not commit them.
- The repository is public: no personal paths, device lists or configs of the user in tracked files.
- Existing comments are partly Chinese, from upstream. Write new ones in English, short, and only for what the code does not show. Known shortcuts are marked `shortcut: <limit>, <when to change it>`.
- Tabs, about 80 columns, K&R braces, as in the surrounding code.
