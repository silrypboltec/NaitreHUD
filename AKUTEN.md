<div align="center">

<img src="assets/naitre-transparency-128.png" alt="NaitreHUD" width="96" />

# The config.AKUTEN Handbook

**Everything NaitreHUD can be told, and how to write it down**

[Start](#start-here) · [Syntax](#syntax) · [Blocks](#blocks) · [Actions](#actions) · [Options](#options) · [Recipes](#recipes) · [Coming from config.conf](#coming-from-configconf) · [Problems](#if-something-does-not-work)

</div>

---

## Start Here

**1.** Write this to `~/.config/naitre/config.AKUTEN`. It is a complete configuration:

```
;; AKUTEN 1
# My desktop

!:=border.width=2=:!
!:=color.focused=#ff2a54=:!

!:< basics:keys
  Alt + Return       -> run kitty
  Alt + q            -> close
  Alt + Left         -> focus left
  Alt + Right        -> focus right
  Alt + 1..9         -> workspace 1..9
  Alt + Shift + 1..9 -> move to workspace 1..9
  Alt + Shift + r    -> reload
  Alt + Shift + x    -> quit
>:!

!:< buttons:mouse
  Alt + Left  -> drag move
  Alt + Right -> drag resize
>:!
```

**2.** Log in again. From now on, `Alt + Shift + r` reads your changes.

> [!TIP]
> [`config.AKUTEN`](config.AKUTEN) in this repository is a full example to copy from. To keep the file in your Nix configuration, use the Home Manager option `wayland.windowManager.naitre.settings = builtins.readFile ./config.AKUTEN;`.

---

## Syntax

The whole format has six parts. Everything else in the file is a note for yourself.

| You write | It is |
|---|---|
| `!:=name=value=:!` | an **option**, or a **variable** of yours |
| `!:.name=item, item.:!` | a **list** |
| `!:< name:kind` … `>:!` | a **block** of lines, such as keybinds |
| `!:< name:sh` … `>:!` | a [**function**](#functions): code of your own |
| `!:=name=:!` or `$name` | the value of a variable or list, or the output of a function |
| `;; text` | a **comment** |

### Options and variables

A name **with a dot** is an option of NaitreHUD. A name **without a dot** is a variable that you make up. Write `$name` or `${name}` to use it.

```
!:=accent=#ff2a54=:!
!:=terminal=kitty=:!

!:=color.focused=$accent=:!
!:=color.maximized=$accent=:!

!:< apps:keys
  Alt + Return -> run $terminal
>:!
```

Names that you did not define stay as they are, so `$HOME` still reaches the shell.

### Functions

A block whose kind is a language is a function. Its lines are code, and nothing in them is changed. Refer to it with `!:=name=:!` or `$name`.

**As a command.** If the reference is all of a line in `startup` or `reload`, or all that follows `run`, the function runs each time the command does:

```
!:=wallpaper=~/Pictures/wall.jpg=:!

!:< background:sh
  if ! pgrep swaybg > /dev/null; then
    swaybg -m fill -i "${wallpaper/#\~/$HOME}"
  fi
>:!

!:< refresh:reload
  !:=background=:!
>:!

!:< looks:keys
  Super + b -> run !:=background=:!
>:!
```

**As a value.** Anywhere else, the reference becomes what the function prints. This happens when the config is read:

```
!:< border:sh
  if [ "$(date +%H)" -ge 20 ]; then echo 1; else echo 3; fi
>:!

!:=border.width=$border=:!
```

- **Languages:** `sh` and `bash` run in bash, `python` in python3. Any other name runs that program with the code on its standard input. Python code starts at the beginning of the line.
- **Variables and lists** are environment variables of the function, as you wrote them: a `~` stays a `~`. In `sh` and `bash`, lists are arrays, `${name[0]}`. In other languages their items are on separate lines.
- **Values have 2 seconds.** NaitreHUD waits for them, so do not start programs or call `hud-msg` there. A function that takes longer or does not exit with 0 is reported, and the line that uses it is skipped. Functions run as a command have no limit.
- A reference in a sentence of your notes runs nothing.

### Values

| Kind | Examples |
|---|---|
| `on` `off` | also `yes` `no`, `true` `false`, `1` `0` |
| number | `5` `-10` |
| fraction | `0.8` `1` `-0.05` |
| color | `#ff2a54`, or `#ff2a54cc` with transparency |
| list | `!:.scroller.presets=0.5, 0.8, 1.0.:!` |

### Notes and comments

Headings, sentences and lists need no marking outside of blocks. Inside a block every line counts, so start notes with `;;` there. Text in `` `backticks` `` and in code blocks is ignored as well.

```
# Looks
I like thin borders.
!:=border.width=1=:!

!:< apps:keys
  ;; the browser
  Alt + b -> run firefox
>:!
```

### Several files

`include` reads more files at this place. Their names have to end in `.AKUTEN`. Paths start with `/`, with `~/`, or at the folder of this file.

```text
!:.include=keys.AKUTEN, ~/notes/rules.AKUTEN.:!
```

If an option is set twice, the later one counts.

### Environment variables

```
!:=env.MOZ_ENABLE_WAYLAND=1=:!
!:=env.XDG_CURRENT_DESKTOP=naitre=:!
```

---

## Blocks

```text
!:< browsing:keys
    ^^^^^^^^ ^^^^
    name     kind
```

- The **name** is up to you: letters, digits and `_`. Use each name only once, even for different kinds (functions have names of their own). A later block replaces an earlier one with the same name.
- The **kind** says what the lines mean:

| Kind | For | A line in it |
|---|---|---|
| [`keys`](#keys) | keyboard | `Alt + q -> close` |
| [`mouse`](#mouse) | mouse buttons | `Alt + Left -> drag move` |
| [`scroll`](#scroll) | mouse wheel, touchpad | `Super + Up -> workspace left` |
| [`swipe`](#swipe) | touchpad gestures | `3 fingers left -> workspace right` |
| [`lid`](#lid) | laptop lid | `close -> run hyprlock` |
| [`startup`, `reload`](#startup-and-reload) | programs to start | `waybar` |
| [`windows`](#windows) | rules for windows | `app=mpv -> float` |
| [`workspaces`](#workspaces) | rules for workspaces | `9 -> layout=infinite` |
| [`monitors`](#monitors) | screens | `eDP-1 -> scale=1.25` |
| [`devices`](#devices) | mice and touchpads | `MX Master -> speed=-0.8` |
| [`layers`](#layers) | bars, launchers | `rofi -> open=zoom` |

You can have as many blocks of a kind as you like, and any [action](#actions) works in any block for keys or buttons.

### `keys`

```
!:< examples:keys
  Alt + Shift + q -> close
  Super + e       -> run thunar
  XF86AudioMute   -> run wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle
>:!
```

- **Modifiers** are `Super`, `Ctrl`, `Shift`, `Alt` and `Hyper`. Upper and lower case do not matter.
- **Keys** have their XKB names: `a`, `1`, `F5`, `Return`, `Space`, `Tab`, `Escape`, `Left`, `comma`, `period`, `plus`, `minus`, `Print`, `XF86AudioRaiseVolume`. Run `wev` and press a key to see its name. `code:24` is the key with that number.

**Ranges** save typing. This is nine lines, and the numbers on both sides count together:

```
!:< spaces:keys
  Alt + 1..9 -> workspace 1..9
>:!
```

**Flags** go behind the key, separated by commas:

| Flag | Meaning |
|---|---|
| `(release)` | Act when the key is released |
| `(locked)` | Also work on the lock screen |
| `(passthrough)` | The program gets the key as well |
| `(symbol)` | Go by the character, not by the place of the key on the keyboard |

```
!:< flags:keys
  Alt + Tab                     -> canvas move start
  Alt + Tab (release)           -> canvas move end
  XF86AudioRaiseVolume (locked) -> run wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%+
>:!
```

#### Modes

`keys.NAME` holds keys that only work in the mode `NAME`. The action `mode NAME` switches to it, and `mode default` goes back. Keys in `keys.common` work in every mode.

```
!:< modes:keys
  Super + r -> mode resize
>:!

!:< resizing:keys.resize
  Left   -> resize by -20 0
  Right  -> resize by 20 0
  Up     -> resize by 0 -20
  Down   -> resize by 0 20
  Escape -> mode default
>:!
```

#### Keys that press other keys

`ydotool` can press keys and buttons for you. The modifiers of the binding do not mix with them, although you still hold them down: this is `Shift` and a right click, without `Alt`.

```
!:< shift_right_click:sh
  ydotool key 42:1; ydotool click 0xC1; ydotool key 42:0
>:!

!:< clicking:keys
  Alt + b -> run !:=shift_right_click=:!
>:!
```

X11 programs may still see the held modifier.

### `mouse`

Buttons are `Left`, `Right`, `Middle`, `Side`, `Extra`, `Forward`, `Back` and `Task`. Two buttons joined with `+` have to be held together.

```
!:< buttons:mouse
  Alt + Left         -> drag move
  Alt + Right        -> drag resize
  Alt + Left + Right -> canvas pan
  Right              -> close
>:!
```

Without a modifier, buttons only work in the overview, so that normal clicks stay normal. Only `Middle` also works on any window.

### `scroll`

`Up`, `Down`, `Left` or `Right`, for the wheel and for two fingers on a touchpad.

```
!:< wheel:scroll
  Super + Up   -> workspace left occupied
  Super + Down -> workspace right occupied
  Alt + Up     -> canvas pan
  Alt + Up     -> canvas zoom
>:!
```

`canvas pan` and `canvas zoom` belong together and work in every direction, whichever one you write. With both, two fingers pan, and the mouse wheel or a pinch zooms. With `canvas pan` alone, the wheel pans as well.

### `swipe`

```
!:< gestures:swipe
  3 fingers left        -> workspace right
  3 fingers right       -> workspace left
  Alt + 4 fingers up    -> toggle overview
>:!
```

### `lid`

```
!:< laptop:lid
  close -> run hyprlock
  open  -> run brightnessctl set 50%
>:!
```

### `startup` and `reload`

With Home Manager, you can also use its options `startup` and `reload`, see the [README](README.md#nixos).

Every line is a shell command of its own, and all of them start at the same time. `startup` runs once. `reload` runs at the start and after every reload.

```
!:< daemons:startup
  waybar
  wl-paste --watch cliphist store
>:!

!:< refresh:reload
  pkill -SIGUSR2 waybar
>:!
```

### `windows`

Left of the arrow is what to look for, `app` (the app id), `title` or both. Right of it is what to do. `float` alone is short for `float=on`.

```
!:< rules:windows
  app=pavucontrol               -> float, width=800, height=600
  app=firefox, title=Picture.in -> float, global, x=90, y=90
  app=discord                   -> workspace=3, open.silent
  app=kitty                     -> opacity.focused=0.9, terminal
  app=keepassxc                 -> private
>:!
```

> [!NOTE]
> `app` and `title` are [regular expressions](https://regex101.com) and match any part: `app=fire` finds `firefox`, `app=^mpv$` only `mpv`. Write `.` in place of a comma. `hud-msg get all-clients` lists both for all open windows.

| Setting | Values | What it does |
|---|---|---|
| `workspace` | `1` to `9` | Open on this workspace |
| `monitor` | text | Open on this monitor |
| `float` | `on` `off` | Float |
| `fullscreen` | `on` `off` | Open in fullscreen |
| `global` | `on` `off` | Show on all workspaces |
| `unglobal` | `on` `off` | Show on all workspaces, but leave it out of layouts, focus and overview. For desktop pets and camera pictures |
| `overlay` | `on` `off` | Always on top |
| `scratchpad` | `on` `off` | Open as a scratchpad window |
| `private` | `on` `off` | [Hide from screenshots and screen sharing](README.md#hiding-windows-from-screen-capture) |
| `terminal` | `on` `off` | This is a terminal, so programs started in it take its place |
| `x` | number | Shift from the middle, from `-100` (left edge) to `100` (right edge) |
| `y` | number | Shift from the middle, from `-100` (top edge) to `100` (bottom edge) |
| `width` | number | Width in pixels, for floating windows |
| `height` | number | Height in pixels, for floating windows |
| `center` | `on` `off` | Whether a floating window opens in the middle, even if it asks for another place |
| `border` | `on` `off` | Border |
| `shadow` | `on` `off` | Shadow |
| `rounded` | `on` `off` | Round corners |
| `blur` | `on` `off` | Blur behind it |
| `animate` | `on` `off` | Animations |
| `fade.in` | `on` `off` | Fade in |
| `fade.out` | `on` `off` | Fade out |
| `open` | `slide` `zoom` `fade` `none` | Animation for opening |
| `close` | `slide` `zoom` `fade` `none` | Animation for closing |
| `opacity.focused` | fraction | Opacity with focus |
| `opacity.unfocused` | fraction | Opacity without focus |
| `scroller.width` | fraction | Width in the scroller layout |
| `scroller.width.when.single` | fraction | The same if it is the only window |
| `focus` | `on` `off` | Whether it can get the focus |
| `swallow` | `on` `off` | Whether it may take the place of the terminal it was started from |
| `size.hints` | `on` `off` | Whether to respect the smallest and largest size it asks for |
| `decorations` | `on` `off` | Let it draw its own title bar |
| `tearing` | `on` `off` | Tearing for this window, see `system.tearing` |
| `shortcuts.inhibit` | `on` `off` | Whether it may take over all keys |
| `open.silent` | `on` `off` | Open without taking the focus |
| `workspace.silent` | `on` `off` | Open on its workspace without going there |
| `force.maximize` | `on` `off` | Tell the program that it is maximized. Helps if it leaves empty space around itself |
| `ignore.maximize` | `on` `off` | Ignore its wish to be maximized. On by default, so `ignore.maximize=off` allows it |
| `ignore.minimize` | `on` `off` | Ignore its wish to be minimized. On by default, so `ignore.minimize=off` allows it |
| `global.key` | keys | Pass this key to the window even without focus, such as push-to-talk |

### `workspaces`

```
!:< layouts:workspaces
  1..8 -> layout=scroller
  9    -> layout=infinite, border=off
>:!
```

| Setting | Values | What it does |
|---|---|---|
| `layout` | [layout](#layouts) | Layout of the workspace |
| `monitor` | name | The rule is only for this monitor |
| `border` | `on` `off` | Window borders |
| `always.shown` | `on` `off` | Bars show the workspace even if it is empty |

#### Layouts

| Layout | Windows are |
|---|---|
| `scroller` | columns in a row that you scroll through |
| `infinite` | anywhere on an [endless canvas](README.md#infinite-layout) |
| `tile` | a master on the left, the others stacked on the right |
| `right_tile` | the same with the master on the right |
| `center_tile` | the same with the master in the middle |
| `grid` | a grid |
| `deck` | a master, and the others on top of each other |
| `monocle` | on top of each other, filling the screen |
| `tgmix` | `tile` for few windows, `grid` for many |
| `vertical_scroller` `vertical_tile` `vertical_grid` `vertical_deck` | the same, turned for upright screens |

### `monitors`

Names are listed by `wlr-randr`. They are regular expressions too, and `.*` is every monitor.

```
!:< screens:monitors
  eDP-1    -> size=1920x1080@60, x=0, y=0, scale=1.25
  HDMI-A-1 -> size=2560x1440@144, x=1536, y=0
  DP-2     -> x=4096, transform=90, layout=vertical_scroller
>:!
```

| Setting | Default | What it does |
|---|---|---|
| `size` | the preferred one | Resolution and refresh rate, as in `1920x1080@60` |
| `x` `y` | `0` | Position of the top left corner. Count in scaled pixels: 1920 at scale 1.25 is 1536 wide |
| `scale` | `1` | Size of everything |
| `transform` | `normal` | `normal` `90` `180` `270` `flipped` `flipped-90` `flipped-180` `flipped-270` |
| `layout` | `scroller` | Layout of workspaces without a rule |
| `master.size` | the option | As the option [`master.size`](#master-layouts) |
| `master.count` | the option | As the option `master.count` |

### `devices`

Names are listed by `sudo libinput list-devices`. A part of the name is enough.

```
!:< pointers:devices
  Synaptics TM2722-001 -> accel=flat, speed=0
  TrackPoint           -> accel=adaptive, speed=-0.4
  MX Master            -> speed=-0.8
>:!
```

| Setting | Values | What it does |
|---|---|---|
| `accel` | `flat` `adaptive` | As [`pointer.accel`](#pointer-and-touchpad), for this device |
| `speed` | -1.0 to 1.0 | As `pointer.speed`, for this device |

### `layers`

Bars, launchers, notifications and wallpapers are layers. Left is their name (namespace), again a regular expression.

```
!:< surfaces:layers
  rofi          -> open=zoom, close=zoom
  notifications -> blur=off, shadow=off
>:!
```

| Setting | Values | What it does |
|---|---|---|
| `open` `close` | `slide` `zoom` `fade` `none` | Animation |
| `blur` | `on` `off` | Blur behind it, if `blur.layers` is on |
| `animate` | `on` `off` | Animations, if `animation.layer.enable` is on |
| `shadow` | `on` `off` | Shadow, if `shadow.layers` is on |

---

## Actions

What can stand to the right of the arrow in `keys`, `mouse`, `scroll`, `swipe` and `lid`. Words in capitals are for you to fill in, and `[...]` can be left out.

### Programs

| Action | What it does |
|---|---|
| `run COMMAND` | Run a command in the shell, so quotes, pipes, `~` and commas work |
| `spawn COMMAND` | Start a program without a shell. Arguments are split at spaces |
| `run on empty WORKSPACE COMMAND` | Go to a workspace, and run the command if it has no windows |

### Windows
`DIRECTION` is `left`, `right`, `up` or `down`.

| Action | What it does |
|---|---|
| `close` | Close the window |
| `focus DIRECTION` | Focus the window in that direction |
| `focus next` | Focus the next window |
| `focus previous` | Focus the previous window |
| `focus last` | Focus the window that had the focus before |
| `swap DIRECTION` | Swap places with the window in that direction |
| `swap next` | Swap places with the next window |
| `swap previous` | Swap places with the previous window |
| `center` | Move a floating window to the middle |
| `move DIRECTION` | Move a floating window by a quarter of the screen, or up to the next window |
| `move by X Y` | Move by so many pixels, such as `move by 50 0` or `move by 0 -50` |
| `move to X Y` | Move to a position. A number with a sign, such as `+10`, is an offset |
| `resize DIRECTION` | Resize by an eighth of the screen, or up to the next window |
| `resize by X Y` | Resize by so many pixels |
| `resize to X Y` | Resize to a size, such as `resize to 800 600` |
| `toggle floating` | Float the window, or tile it again |
| `toggle fullscreen` | Fullscreen |
| `toggle fake fullscreen` | Tell the program that it is fullscreen, but keep the window as it is |
| `toggle maximized` | Fill the screen, but keep bars and gaps |
| `toggle global` | Show the window on all workspaces |
| `toggle overlay` | Keep the window above all others |
| `toggle border` | Show or hide the borders of all windows |

### Scratchpad
Minimized windows wait in the scratchpad.

| Action | What it does |
|---|---|
| `minimize` | Hide the window |
| `restore` | Bring back a hidden window as a normal one |
| `toggle scratchpad` | Show the hidden windows one after the other, floating above everything |
| `toggle scratchpad app APP TITLE COMMAND` | Show or hide the window with this app id and title, and run the command if there is none. Write `none` for the one you do not need |

### Workspaces
`WORKSPACE` is a number from 1 to 9. With `synced` at the end, all monitors switch.

| Action | What it does |
|---|---|
| `workspace WORKSPACE [synced]` | Go to a workspace. `1\|3` shows two at once, `all` shows all of them |
| `workspace left [synced]` | Go to the workspace before this one |
| `workspace right [synced]` | Go to the workspace after this one |
| `workspace left occupied [synced]` | The same, but skip empty workspaces |
| `workspace right occupied [synced]` | The same, but skip empty workspaces |
| `workspace on monitor WORKSPACE MONITOR` | Go to a workspace of another monitor |
| `move to workspace WORKSPACE [synced]` | Move the window to a workspace and follow it |
| `move to workspace left [synced]` | Move the window to the workspace before this one |
| `move to workspace right [synced]` | Move the window to the workspace after this one |
| `move to workspace on monitor WORKSPACE MONITOR` | Move the window to a workspace of another monitor |
| `send to workspace WORKSPACE` | Move the window to a workspace, but stay here |
| `toggle workspace WORKSPACE` | Show the windows of another workspace in addition to this one |
| `toggle window on workspace WORKSPACE` | Have the window on one more workspace |
| `combine workspace WORKSPACE` | Hold the modifier and press several numbers to see those workspaces together |
| `toggle overview [always]` | Show all windows. `always` closes it on the second press even with `overview.tab` |

### Layouts and gaps

| Action | What it does |
|---|---|
| `layout LAYOUT` | Use a [layout](#layouts) |
| `layout next` | Use the next layout of `layout.cycle` |
| `column width FRACTION` | Scroller: set the width of the window |
| `column width next` | Scroller: use the next width of `scroller.presets` |
| `stack left` | Scroller: put the window below the one to the left, or take it out of a stack |
| `stack right` | Scroller: the same to the right |
| `unstack DIRECTION` | Scroller: take the window out of its stack, to the left or right |
| `master promote` | Make the window the master |
| `master count N` | Change the number of master windows, `1` or `-1` |
| `master size FRACTION` | Change the size of the master area, `0.05` or `-0.05`. `1.5` sets it to 0.5 |
| `gaps N` | Change all gaps by so many pixels, `1` or `-1` |
| `toggle gaps` | Gaps on or off |

### Canvas
For workspaces with the layout `infinite`. See [Infinite Layout](README.md#infinite-layout).

| Action | What it does |
|---|---|
| `canvas pan` | Move the view. For `mouse` and `scroll` lines |
| `canvas zoom [STEPS]` | Zoom with the wheel or a pinch in `scroll`. In `keys` and `mouse`, add steps of 10%, such as `1` or `-1` |
| `canvas zoom reset` | Zoom back to 100% |
| `canvas center` | Move the view to the window |
| `canvas call window` | Move the window into the view |
| `canvas move` | Move the view with the mouse while a button is held. For `mouse` lines |
| `canvas move start` | Start to move the view with the mouse. For `keys` lines |
| `canvas move end` | Stop it. Bind it to the same key with `(release)` |
| `toggle minimap` | Small map of the canvas |

### Cell prompts
See [Cell Prompts](README.md#cell-prompts).

| Action | What it does |
|---|---|
| `toggle prompts` | Show or hide the prompts |
| `new prompt` | Open a prompt without a window |
| `keymap` | Show or close a list of all your key bindings. `Escape` closes it too |

### Mouse
Only for `mouse` lines.

| Action | What it does |
|---|---|
| `drag move` | Move the window while the button is held |
| `drag resize` | Resize the window while the button is held |

### Monitors
`MONITOR` is a name such as `eDP-1`, listed by `wlr-randr`.

| Action | What it does |
|---|---|
| `focus monitor MONITOR` | Focus a monitor. Also takes a direction |
| `move to monitor MONITOR [keep]` | Move the window to a monitor. Also takes a direction. `keep` stays on the same workspace number |
| `monitor on MONITOR` | Turn a monitor on |
| `monitor off MONITOR` | Turn a monitor off |
| `toggle monitor MONITOR` | Turn it on or off |
| `virtual monitor new` | Add a monitor that is not there, for example to stream it |
| `virtual monitor remove all` | Remove all of them |

### System

| Action | What it does |
|---|---|
| `reload` | Read the configuration again |
| `set OPTION VALUE` | Change any [option](#options) until the next reload, such as `set border.width 0` |
| `mode NAME` | Switch to the keys of another [mode](#modes). `mode default` goes back |
| `keyboard layout next` | Use the next layout of `keyboard.layout` |
| `toggle touchpad` | Touchpad on or off |
| `vt N` | Go to a virtual terminal. `Ctrl + Alt + F1` to `F12` always do this |
| `quit` | End NaitreHUD |

---

## Options

All of them are written as `!:=name=value=:!`, and lists as `!:.name=item, item.:!`. Leave out what you do not want to change.

### Borders and opacity

| Option | Default | Values | What it does |
|---|---|---|---|
| `border.width` | `4` | 0 to 200 | Thickness of the window border in pixels |
| `border.radius` | `0` | 0 to 100 | Roundness of the window corners in pixels |
| `border.when.single` | `on` | `on` `off` | Keep the border if there is only one window |
| `border.radius.when.single` | `on` | `on` `off` | Keep the round corners if there is only one window |
| `opacity.focused` | `1.0` | 0.0 to 1.0 | Opacity of the focused window |
| `opacity.unfocused` | `1.0` | 0.0 to 1.0 | Opacity of all other windows |
| `prompt.titlebar` | `off` | `on` `off` | Show the cell prompt as a title bar instead of floating over the window |

### Colors
Write colors as `#rrggbb`, or `#rrggbbaa` with transparency. The colors of special states are shown on the border of the focused window.

| Option | Default | Values | What it does |
|---|---|---|---|
| `color.background` | `#323232` | color | Desktop background. Needs a restart |
| `color.border` | `#444444` | color | Border of windows without focus |
| `color.focused` | `#c66b25` | color | Border of the focused window |
| `color.maximized` | `#89aa61` | color | Border of a maximized window |
| `color.urgent` | `#ad401f` | color | Border of a window that wants attention |
| `color.scratchpad` | `#516c93` | color | Border of a scratchpad window |
| `color.global` | `#b153a7` | color | Border of a window shown on all workspaces |
| `color.overlay` | `#14a57c` | color | Border of a window that is always on top |
| `color.shadow` | `#000000` | color | Color of the shadows |

### Gaps
All in pixels.

| Option | Default | Values | What it does |
|---|---|---|---|
| `gaps.inner.horizontal` | `5` | 0 to 1000 | Between windows next to each other |
| `gaps.inner.vertical` | `5` | 0 to 1000 | Between windows above each other |
| `gaps.outer.horizontal` | `10` | 0 to 1000 | Between windows and the left and right screen edge |
| `gaps.outer.vertical` | `10` | 0 to 1000 | Between windows and the top and bottom screen edge |
| `gaps.smart` | `off` | `on` `off` | No gaps if there is only one window |

### Blur
Shows through transparent windows, so lower the opacity to see it.

| Option | Default | Values | What it does |
|---|---|---|---|
| `blur.enable` | `off` | `on` `off` | Blur what is behind transparent windows |
| `blur.layers` | `off` | `on` `off` | Blur behind bars, launchers and notifications too |
| `blur.optimized` | `on` | `on` `off` | Cheaper blur that only takes the background into account |
| `blur.passes` | `1` | 0 to 10 | How often the blur is applied. More is smoother and slower |
| `blur.radius` | `5` | 0 to 100 | Strength of each pass |
| `blur.noise` | `0.02` | 0.0 to 1.0 | Grain on top of the blur |
| `blur.brightness` | `0.9` | 0.0 to 1.0 | Brightness of the blurred picture |
| `blur.contrast` | `0.9` | 0.0 to 1.0 | Contrast of the blurred picture |
| `blur.saturation` | `1.2` | 0.0 to 1.0 | Color strength of the blurred picture. Values above 1.0 count as 1.0 |

### Shadows

| Option | Default | Values | What it does |
|---|---|---|---|
| `shadow.enable` | `off` | `on` `off` | Shadows below windows |
| `shadow.floating.only` | `on` | `on` `off` | Only floating windows get one |
| `shadow.layers` | `off` | `on` `off` | Shadows below bars, launchers and notifications too |
| `shadow.size` | `10` | 0 to 100 | How far the shadow reaches, in pixels |
| `shadow.blur` | `15` | 0 to 100 | Softness of its edge |
| `shadow.x` | `0` | -1000 to 1000 | Shift to the right |
| `shadow.y` | `0` | -1000 to 1000 | Shift down |

### Animations
Durations are in milliseconds. Curves are the four numbers of a [cubic bezier](https://cubic-bezier.com) curve.

| Option | Default | Values | What it does |
|---|---|---|---|
| `animation.enable` | `on` | `on` `off` | Animations at all |
| `animation.open` | `slide` | `slide` `zoom` `fade` `none` | How windows appear |
| `animation.close` | `zoom` | `slide` `zoom` `fade` `none` | How windows disappear |
| `animation.layer.enable` | `off` | `on` `off` | Animate bars, launchers and notifications too |
| `animation.layer.open` | `fade` | `slide` `zoom` `fade` `none` | How they appear |
| `animation.layer.close` | `fade` | `slide` `zoom` `fade` `none` | How they disappear |
| `animation.fade.in` | `on` | `on` `off` | Fade in while opening |
| `animation.fade.out` | `on` | `on` `off` | Fade out while closing |
| `animation.fade.in.opacity` | `0.5` | 0.0 to 1.0 | Opacity at the start of fading in |
| `animation.fade.out.opacity` | `0.5` | 0.0 to 1.0 | Opacity at the start of fading out |
| `animation.zoom.start` | `0.3` | 0.1 to 1.0 | Size at which `zoom` starts, compared to the window |
| `animation.zoom.end` | `0.8` | 0.1 to 1.0 | Size at which `zoom` ends |
| `animation.workspace.direction` | `horizontal` | `vertical` `horizontal` | Direction in which workspaces move |
| `animation.duration.move` | `500` | up to 50000 | Moving and resizing |
| `animation.duration.open` | `400` | up to 50000 | Opening |
| `animation.duration.close` | `300` | up to 50000 | Closing |
| `animation.duration.focus` | `0` | up to 50000 | Change of color and opacity with the focus |
| `animation.duration.workspace` | `300` | up to 50000 | Switching workspaces |
| `animation.curve.move` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Moving and resizing |
| `animation.curve.open` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Opening |
| `animation.curve.close` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Closing |
| `animation.curve.focus` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Focus |
| `animation.curve.workspace` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Switching workspaces |
| `animation.curve.fade.in` | `0.46, 1.0, 0.29, 0.99` | list of 4 | Fading in |
| `animation.curve.fade.out` | `0.5, 0.5, 0.5, 0.5` | list of 4 | Fading out |

### Keyboard
The layout names are those of XKB, listed by `man xkeyboard-config`. Several layouts are separated by commas.

| Option | Default | Values | What it does |
|---|---|---|---|
| `keyboard.layout` | not set | text | Layout, such as `us`, `de` or `us(altgr-intl)` |
| `keyboard.variant` | not set | text | Variant of the layout, such as `nodeadkeys` |
| `keyboard.options` | not set | text | Options, such as `ctrl:nocaps`. More than one is a list |
| `keyboard.model` | not set | text | Keyboard model |
| `keyboard.rules` | not set | text | XKB rules file |
| `keyboard.repeat.rate` | `25` | 1 to 1000 | Repeats per second while a key is held |
| `keyboard.repeat.delay` | `600` | 1 to 20000 | Milliseconds until a held key repeats |
| `keyboard.numlock` | `off` | `on` `off` | Turn on Num Lock at the start |

### Pointer and touchpad
`pointer` is every pointing device, `mouse` and `touchpad` only that kind. For a single device, see [`devices`](#devices).

| Option | Default | Values | What it does |
|---|---|---|---|
| `pointer.accel` | `adaptive` | `flat` `adaptive` | `flat` moves the same distance at any speed, `adaptive` goes further if you move faster |
| `pointer.speed` | `0` | -1.0 to 1.0 | Pointer speed |
| `pointer.left.handed` | `off` | `on` `off` | Swap the left and right button |
| `pointer.middle.emulation` | `off` | `on` `off` | Left and right button together act as the middle button |
| `pointer.scroll.method` | `two-finger` | `none` `two-finger` `edge` `button` | What scrolls: two fingers, the touchpad edge, or moving while a button is held |
| `pointer.scroll.button` | `middle` | `left` `right` `middle` `side` `extra` | The button for the method `button` |
| `pointer.scroll.speed` | `1.0` | 0.1 to 10.0 | Factor for the scroll distance |
| `pointer.scroll.bind.delay` | `100` | 0 to 1000 | Milliseconds between two actions of a [`scroll`](#scroll) line |
| `pointer.events` | `on` | `on` `off` `off-with-external-mouse` | Turn pointing devices off, always or while an external mouse is connected |
| `mouse.natural.scroll` | `off` | `on` `off` | Contents follow the wheel, as on a phone |
| `touchpad.enable` | `on` | `on` `off` | Use the touchpad |
| `touchpad.natural.scroll` | `off` | `on` `off` | Contents follow the fingers, as on a phone |
| `touchpad.tap` | `on` | `on` `off` | Tap to click |
| `touchpad.tap.drag` | `on` | `on` `off` | Tap and move to drag |
| `touchpad.tap.drag.lock` | `on` | `on` `off` | Lifting the finger for a moment does not end the drag |
| `touchpad.tap.buttons` | `left-right-middle` | `left-right-middle` `left-middle-right` | Buttons for a tap with one, two and three fingers |
| `touchpad.click` | `areas` | `none` `areas` `fingers` | Pressing the touchpad: the button depends on the place (`areas`) or on the number of `fingers` |
| `touchpad.while.typing` | `off` | `on` `off` | Whether the touchpad works while you type |
| `touchpad.swipe.threshold` | `1` | 1 to 1000 | Distance after which a swipe counts |

### Cursor and focus

| Option | Default | Values | What it does |
|---|---|---|---|
| `cursor.size` | `24` | 4 to 512 | Size in pixels |
| `cursor.theme` | not set | text | Name of the cursor theme |
| `cursor.hide.after` | `0` | 0 to 36000 | Hide the cursor after so many seconds without use. `0` is never |
| `cursor.follows.focus` | `on` | `on` `off` | Move the cursor to the window that gets the focus |
| `focus.follows.cursor` | `on` | `on` `off` | Focus the window below the cursor |
| `focus.on.activate` | `on` | `on` `off` | Windows may take the focus when they ask for it |
| `focus.across.monitors` | `off` | `on` `off` | `focus left` and so on continue on the next monitor |
| `focus.across.workspaces` | `off` | `on` `off` | `focus left` and so on continue on the next workspace with windows. Goes before `focus.across.monitors` |
| `swap.across.monitors` | `off` | `on` `off` | `swap left` and so on continue on the next monitor |

### Scroller layout
Widths are a part of the screen: `0.5` is half of it. In `vertical_scroller` they are heights.

| Option | Default | Values | What it does |
|---|---|---|---|
| `scroller.width` | `0.9` | 0.1 to 1.0 | Width of new windows |
| `scroller.width.when.single` | `1.0` | 0.1 to 1.0 | Width of a window that is alone |
| `scroller.width.ignore.single` | `off` | `on` `off` | Let a window that is alone keep its own width |
| `scroller.presets` | not set | 0.1 to 1.0 each | Widths that `column width next` goes through |
| `scroller.margin` | `20` | 0 to 1000 | Pixels kept free at both sides, where the neighbours peek in |
| `scroller.focus.center` | `off` | `on` `off` | Always center the focused window |
| `scroller.prefer.center` | `off` | `on` `off` | Center the focused window if it does not fit next to the previous one |
| `scroller.focus.edge` | `on` | `on` `off` | Hovering also focuses windows that are partly outside of the screen |
| `scroller.stack.loop` | `off` | `on` `off` | `stack left` on the first window continues with the last one, and the other way round |

### Master layouts
For `tile`, `right_tile`, `center_tile`, `deck` and their vertical versions: the master area holds the most important windows, the others share the rest.

| Option | Default | Values | What it does |
|---|---|---|---|
| `master.new` | `on` | `on` `off` | New windows become the master |
| `master.size` | `0.55` | 0.1 to 0.9 | Part of the screen for the master area |
| `master.count` | `1` | 1 to 1000 | Number of windows in the master area |
| `master.center.fill` | `off` | `on` `off` | `center_tile`: the master fills the screen while there are no other windows |
| `master.center.when.single` | `on` | `on` `off` | `center_tile`: keep the master in the middle if there is only one other window |

### Workspaces, overview and scratchpad

| Option | Default | Values | What it does |
|---|---|---|---|
| `layout.cycle` | not set | [layouts](#layouts) | List of layouts that `layout next` goes through. All of them if not set |
| `workspace.back.and.forth` | `off` | `on` `off` | `workspace 3` on workspace 3 goes back to the previous one |
| `overview.tab` | `off` | `on` `off` | Alt-Tab style: pressing the key of `toggle overview` again selects the next window, releasing the modifier opens it |
| `overview.corner` | `on` | `on` `off` | Open the overview by moving the cursor into the bottom left corner |
| `overview.corner.size` | `10` | 1 to 1000 | Size of that corner in pixels |
| `overview.gaps.inner` | `5` | 0 to 1000 | Pixels between windows in the overview |
| `overview.gaps.outer` | `30` | 0 to 1000 | Pixels at the screen edge in the overview |
| `scratchpad.width` | `0.8` | 0.1 to 1.0 | Width of scratchpad windows, as a part of the screen |
| `scratchpad.height` | `0.9` | 0.1 to 1.0 | Their height |
| `scratchpad.single` | `on` | `on` `off` | Show only one scratchpad window at a time |
| `scratchpad.across.monitors` | `off` | `on` `off` | One scratchpad for all monitors |

### Dragging windows

| Option | Default | Values | What it does |
|---|---|---|---|
| `drag.to.tile` | `off` | `on` `off` | A tiled window that you drag is tiled again where you drop it. Otherwise it floats |
| `snap.enable` | `off` | `on` `off` | Floating windows snap to edges |
| `snap.distance` | `30` | 0 to 99999 | Distance in pixels at which they snap |

### System

| Option | Default | Values | What it does |
|---|---|---|---|
| `system.adaptive.sync` | `off` | `on` `off` | Variable refresh rate (VRR, FreeSync, G-Sync) |
| `system.hdr` | `off` | `on` `off` | HDR on monitors that support it, without blur and shadows. Needs a restart, see [README.md](README.md#hdr) |
| `system.tearing` | `off` | `off` `on` `fullscreen` | Less delay in games, but visible tearing. `on` is for windows that ask for it, `fullscreen` for all fullscreen windows |
| `system.explicit.sync` | `off` | `on` `off` | Explicit sync (`linux-drm-syncobj`). Needs a restart |
| `system.xwayland.persist` | `on` | `on` `off` | Keep XWayland running without X11 windows. Needs a restart |
| `system.shortcuts.inhibit` | `on` | `on` `off` | Windows such as virtual machines may take over all keys |
| `system.lock.transparent` | `off` | `on` `off` | Lock screens may show what is behind them |
| `system.idle.inhibit.hidden` | `off` | `on` `off` | Windows that keep the screen on do so even when they are not visible |

---

## Recipes

**Media keys**

```
!:< media:keys
  XF86AudioRaiseVolume  (locked) -> run wpctl set-volume -l 1.0 @DEFAULT_AUDIO_SINK@ 5%+
  XF86AudioLowerVolume  (locked) -> run wpctl set-volume @DEFAULT_AUDIO_SINK@ 5%-
  XF86AudioMute         (locked) -> run wpctl set-mute @DEFAULT_AUDIO_SINK@ toggle
  XF86MonBrightnessUp   (locked) -> run brightnessctl set 5%+
  XF86MonBrightnessDown (locked) -> run brightnessctl set 5%-
>:!
```

**A terminal that drops in with one key**

```
!:< dropdown:keys
  Alt + grave -> toggle scratchpad app dropdown none kitty --class dropdown
>:!
```

**Glass windows**

```
!:=opacity.unfocused=0.8=:!
!:=blur.enable=on=:!
!:=blur.passes=3=:!
```

**Calm: no gaps, no animations, thin borders**

```
!:=animation.enable=off=:!
!:=border.width=1=:!
!:=gaps.inner.horizontal=0=:!
!:=gaps.inner.vertical=0=:!
!:=gaps.outer.horizontal=0=:!
!:=gaps.outer.vertical=0=:!
```

**An endless canvas on workspace 9**

```
!:< endless:workspaces
  9 -> layout=infinite
>:!

!:< canvas:keys
  Alt + c         -> canvas center
  Alt + m         -> toggle minimap
  Alt + Shift + z -> canvas zoom reset
>:!

!:< canvas_buttons:mouse
  Alt + Left + Right -> canvas pan
>:!
```

**Focus mode: hide the borders and gaps with one key, reload to get them back**

```
!:< calm:keys
  Super + z         -> set border.width 0
  Super + g         -> toggle gaps
  Super + Shift + z -> reload
>:!
```

---

## Coming From config.conf

`config.conf`, the format of older versions, is not read anymore. These tables have the new name of everything in it. `hud-msg` still takes the old names of actions.

| config.conf | config.AKUTEN |
|---|---|
| `borderpx=2` | `!:=border.width=2=:!` |
| `focuscolor=0xff2a54ff` | `!:=color.focused=#ff2a54=:!` |
| `bind=Alt+Shift,q,killclient` | `Alt + Shift + q -> close` in `keys` |
| `bind=NONE,Print,spawn,grim` | `Print -> run grim` in `keys` |
| `bindl=` `bindr=` `bindp=` `binds=` | `(locked)` `(release)` `(passthrough)` `(symbol)` |
| `keymode=resize` | a block of the kind `keys.resize` |
| `mousebind=Alt,btn_left,moveresize,curmove` | `Alt + Left -> drag move` in `mouse` |
| `axisbind=SUPER,UP,viewtoleft` | `Super + Up -> workspace left` in `scroll` |
| `gesturebind=NONE,left,3,viewtoright` | `3 fingers left -> workspace right` in `swipe` |
| `switchbind=fold,spawn,hyprlock` | `close -> run hyprlock` in `lid` |
| `windowrule=isnoborder:1,appid:mpv` | `app=mpv -> border=off` in `windows` |
| `tagrule=id:9,layout_name:infinite` | `9 -> layout=infinite` in `workspaces` |
| `exec-once=waybar` | `waybar` in `startup` |
| `exec=...` | a line in `reload` |
| `env=NAME,value` | `!:=env.NAME=value=:!` |
| `source=FILE` | `!:.include=FILE.:!` |

> [!IMPORTANT]
> Names that said no are turned around: `no_border_when_single=1` is `border.when.single=off`, and `disable_trackpad=1` is `touchpad.enable=off`.

<details>
<summary><b>Every option</b></summary>

| config.conf | config.AKUTEN |
|---|---|
| `animations` | `animation.enable` |
| `animation_type_open` | `animation.open` |
| `animation_type_close` | `animation.close` |
| `animation_fade_in` | `animation.fade.in` |
| `animation_fade_out` | `animation.fade.out` |
| `fadein_begin_opacity` | `animation.fade.in.opacity` |
| `fadeout_begin_opacity` | `animation.fade.out.opacity` |
| `zoom_initial_ratio` | `animation.zoom.start` |
| `zoom_end_ratio` | `animation.zoom.end` |
| `tag_animation_direction` | `animation.workspace.direction` |
| `animation_duration_move` | `animation.duration.move` |
| `animation_duration_open` | `animation.duration.open` |
| `animation_duration_close` | `animation.duration.close` |
| `animation_duration_focus` | `animation.duration.focus` |
| `animation_duration_tag` | `animation.duration.workspace` |
| `animation_curve_move` | `animation.curve.move` |
| `animation_curve_open` | `animation.curve.open` |
| `animation_curve_close` | `animation.curve.close` |
| `animation_curve_focus` | `animation.curve.focus` |
| `animation_curve_tag` | `animation.curve.workspace` |
| `animation_curve_opafadein` | `animation.curve.fade.in` |
| `animation_curve_opafadeout` | `animation.curve.fade.out` |
| `layer_animations` | `animation.layer.enable` |
| `layer_animation_type_open` | `animation.layer.open` |
| `layer_animation_type_close` | `animation.layer.close` |
| `blur` | `blur.enable` |
| `blur_layer` | `blur.layers` |
| `blur_optimized` | `blur.optimized` |
| `blur_params_num_passes` | `blur.passes` |
| `blur_params_radius` | `blur.radius` |
| `blur_params_noise` | `blur.noise` |
| `blur_params_brightness` | `blur.brightness` |
| `blur_params_contrast` | `blur.contrast` |
| `blur_params_saturation` | `blur.saturation` |
| `borderpx` | `border.width` |
| `border_radius` | `border.radius` |
| `no_border_when_single` | `border.when.single` |
| `no_radius_when_single` | `border.radius.when.single` |
| `rootcolor` | `color.background` |
| `bordercolor` | `color.border` |
| `focuscolor` | `color.focused` |
| `maximizescreencolor` | `color.maximized` |
| `urgentcolor` | `color.urgent` |
| `scratchpadcolor` | `color.scratchpad` |
| `globalcolor` | `color.global` |
| `overlaycolor` | `color.overlay` |
| `shadowscolor` | `color.shadow` |
| `cursor_size` | `cursor.size` |
| `cursor_theme` | `cursor.theme` |
| `cursor_hide_timeout` | `cursor.hide.after` |
| `warpcursor` | `cursor.follows.focus` |
| `sloppyfocus` | `focus.follows.cursor` |
| `focus_on_activate` | `focus.on.activate` |
| `focus_cross_monitor` | `focus.across.monitors` |
| `focus_cross_tag` | `focus.across.workspaces` |
| `exchange_cross_monitor` | `swap.across.monitors` |
| `gappih` | `gaps.inner.horizontal` |
| `gappiv` | `gaps.inner.vertical` |
| `gappoh` | `gaps.outer.horizontal` |
| `gappov` | `gaps.outer.vertical` |
| `smartgaps` | `gaps.smart` |
| `xkb_rules_layout` | `keyboard.layout` |
| `xkb_rules_variant` | `keyboard.variant` |
| `xkb_rules_options` | `keyboard.options` |
| `xkb_rules_model` | `keyboard.model` |
| `xkb_rules_rules` | `keyboard.rules` |
| `repeat_rate` | `keyboard.repeat.rate` |
| `repeat_delay` | `keyboard.repeat.delay` |
| `numlockon` | `keyboard.numlock` |
| `circle_layout` | `layout.cycle` |
| `new_is_master` | `master.new` |
| `default_mfact` | `master.size` |
| `default_nmaster` | `master.count` |
| `center_master_overspread` | `master.center.fill` |
| `center_when_single_stack` | `master.center.when.single` |
| `scroller_structs` | `scroller.margin` |
| `scroller_default_proportion` | `scroller.width` |
| `scroller_default_proportion_single` | `scroller.width.when.single` |
| `scroller_ignore_proportion_single` | `scroller.width.ignore.single` |
| `scroller_proportion_preset` | `scroller.presets` |
| `scroller_focus_center` | `scroller.focus.center` |
| `scroller_prefer_center` | `scroller.prefer.center` |
| `edge_scroller_pointer_focus` | `scroller.focus.edge` |
| `stacker_loop` | `scroller.stack.loop` |
| `mouse_natural_scrolling` | `mouse.natural.scroll` |
| `accel_profile` | `pointer.accel` |
| `accel_speed` | `pointer.speed` |
| `left_handed` | `pointer.left.handed` |
| `middle_button_emulation` | `pointer.middle.emulation` |
| `scroll_method` | `pointer.scroll.method` |
| `scroll_button` | `pointer.scroll.button` |
| `axis_scroll_factor` | `pointer.scroll.speed` |
| `axis_bind_apply_timeout` | `pointer.scroll.bind.delay` |
| `send_events_mode` | `pointer.events` |
| `disable_trackpad` | `touchpad.enable` |
| `tap_to_click` | `touchpad.tap` |
| `tap_and_drag` | `touchpad.tap.drag` |
| `drag_lock` | `touchpad.tap.drag.lock` |
| `button_map` | `touchpad.tap.buttons` |
| `click_method` | `touchpad.click` |
| `trackpad_natural_scrolling` | `touchpad.natural.scroll` |
| `disable_while_typing` | `touchpad.while.typing` |
| `swipe_min_threshold` | `touchpad.swipe.threshold` |
| `focused_opacity` | `opacity.focused` |
| `unfocused_opacity` | `opacity.unfocused` |
| `ov_tab_mode` | `overview.tab` |
| `enable_hotarea` | `overview.corner` |
| `hotarea_size` | `overview.corner.size` |
| `overviewgappi` | `overview.gaps.inner` |
| `overviewgappo` | `overview.gaps.outer` |
| `cell_swallows_window` | `prompt.titlebar` |
| `scratchpad_width_ratio` | `scratchpad.width` |
| `scratchpad_height_ratio` | `scratchpad.height` |
| `single_scratchpad` | `scratchpad.single` |
| `scratchpad_cross_monitor` | `scratchpad.across.monitors` |
| `shadows` | `shadow.enable` |
| `layer_shadows` | `shadow.layers` |
| `shadow_only_floating` | `shadow.floating.only` |
| `shadows_size` | `shadow.size` |
| `shadows_blur` | `shadow.blur` |
| `shadows_position_x` | `shadow.x` |
| `shadows_position_y` | `shadow.y` |
| `enable_floating_snap` | `snap.enable` |
| `snap_distance` | `snap.distance` |
| `drag_tile_to_tile` | `drag.to.tile` |
| `adaptive_sync` | `system.adaptive.sync` |
| `hdr` | `system.hdr` |
| `syncobj_enable` | `system.explicit.sync` |
| `allow_tearing` | `system.tearing` |
| `xwayland_persistence` | `system.xwayland.persist` |
| `allow_shortcuts_inhibit` | `system.shortcuts.inhibit` |
| `allow_lock_transparent` | `system.lock.transparent` |
| `idleinhibit_ignore_visible` | `system.idle.inhibit.hidden` |
| `view_current_to_back` | `workspace.back.and.forth` |

</details>

<details>
<summary><b>Every action</b></summary>

| config.conf | config.AKUTEN |
|---|---|
| `spawn_shell` | `run` |
| `spawn` | `spawn` |
| `spawn_on_empty` | `run on empty` |
| `killclient` | `close` |
| `focusdir` | `focus` |
| `focusstack` | `focus next` |
| `focusstack` | `focus previous` |
| `focuslast` | `focus last` |
| `focusmon` | `focus monitor` |
| `exchange_client` | `swap` |
| `exchange_stack_client` | `swap next` |
| `exchange_stack_client` | `swap previous` |
| `centerwin` | `center` |
| `minimized` | `minimize` |
| `restore_minimized` | `restore` |
| `smartmovewin` | `move` |
| `movewin` | `move by` |
| `movewin` | `move to` |
| `smartresizewin` | `resize` |
| `resizewin` | `resize by` |
| `resizewin` | `resize to` |
| `togglefloating` | `toggle floating` |
| `togglefullscreen` | `toggle fullscreen` |
| `togglefakefullscreen` | `toggle fake fullscreen` |
| `togglemaximizescreen` | `toggle maximized` |
| `toggleglobal` | `toggle global` |
| `toggleoverlay` | `toggle overlay` |
| `toggle_render_border` | `toggle border` |
| `toggle_scratchpad` | `toggle scratchpad` |
| `toggle_named_scratchpad` | `toggle scratchpad app` |
| `view` | `workspace` |
| `viewtoleft` | `workspace left` |
| `viewtoright` | `workspace right` |
| `viewtoleft_have_client` | `workspace left occupied` |
| `viewtoright_have_client` | `workspace right occupied` |
| `viewcrossmon` | `workspace on monitor` |
| `tag` | `move to workspace` |
| `tagtoleft` | `move to workspace left` |
| `tagtoright` | `move to workspace right` |
| `tagcrossmon` | `move to workspace on monitor` |
| `tagmon` | `move to monitor` |
| `tagsilent` | `send to workspace` |
| `toggleview` | `toggle workspace` |
| `toggletag` | `toggle window on workspace` |
| `comboview` | `combine workspace` |
| `setlayout` | `layout` |
| `switch_layout` | `layout next` |
| `zoom` | `master promote` |
| `incnmaster` | `master count` |
| `setmfact` | `master size` |
| `set_proportion` | `column width` |
| `switch_proportion_preset` | `column width next` |
| `scroller_stack_left` | `stack left` |
| `scroller_stack_right` | `stack right` |
| `scroller_unstack` | `unstack` |
| `incgaps` | `gaps` |
| `togglegaps` | `toggle gaps` |
| `toggleoverview` | `toggle overview` |
| `infinite_pan` | `canvas pan` |
| `infinite_zoom` | `canvas zoom` |
| `infinite_zoom_reset` | `canvas zoom reset` |
| `infinite_center` | `canvas center` |
| `infinite_call_window` | `canvas call window` |
| `infinite_move` | `canvas move` |
| `infinite_move_start` | `canvas move start` |
| `infinite_move_end` | `canvas move end` |
| `infinimap` | `toggle minimap` |
| `toggle_cell_prompt` | `toggle prompts` |
| `new_cell_prompt` | `new prompt` |
| `keymap` | `keymap` |
| `moveresize` | `drag move` |
| `moveresize` | `drag resize` |
| `enable_monitor` | `monitor on` |
| `disable_monitor` | `monitor off` |
| `toggle_monitor` | `toggle monitor` |
| `create_virtual_output` | `virtual monitor new` |
| `destroy_all_virtual_output` | `virtual monitor remove all` |
| `setoption` | `set` |
| `setkeymode` | `mode` |
| `switch_keyboard_layout` | `keyboard layout next` |
| `toggle_trackpad_enable` | `toggle touchpad` |
| `reload_config` | `reload` |
| `chvt` | `vt` |
| `quit` | `quit` |

</details>

<details>
<summary><b>Every rule setting</b></summary>

| config.conf | config.AKUTEN |
|---|---|
| `appid` | `app` |
| `title` | `title` |
| `tags` | `workspace` |
| `monitor` | `monitor` |
| `isfloating` | `float` |
| `isfullscreen` | `fullscreen` |
| `isglobal` | `global` |
| `isunglobal` | `unglobal` |
| `isoverlay` | `overlay` |
| `isnamedscratchpad` | `scratchpad` |
| `shield_when_capture` | `private` |
| `isterm` | `terminal` |
| `offsetx` | `x` |
| `offsety` | `y` |
| `width` | `width` |
| `height` | `height` |
| `no_force_center` | `center` |
| `isnoborder` | `border` |
| `isnoshadow` | `shadow` |
| `isnoradius` | `rounded` |
| `noblur` | `blur` |
| `isnoanimation` | `animate` |
| `nofadein` | `fade.in` |
| `nofadeout` | `fade.out` |
| `animation_type_open` | `open` |
| `animation_type_close` | `close` |
| `focused_opacity` | `opacity.focused` |
| `unfocused_opacity` | `opacity.unfocused` |
| `scroller_proportion` | `scroller.width` |
| `scroller_proportion_single` | `scroller.width.when.single` |
| `nofocus` | `focus` |
| `noswallow` | `swallow` |
| `isnosizehint` | `size.hints` |
| `allow_csd` | `decorations` |
| `force_tearing` | `tearing` |
| `allow_shortcuts_inhibit` | `shortcuts.inhibit` |
| `isopensilent` | `open.silent` |
| `istagsilent` | `workspace.silent` |
| `force_maximize` | `force.maximize` |
| `ignore_maximize` | `ignore.maximize` |
| `ignore_minimize` | `ignore.minimize` |
| `globalkeybinding` | `global.key` |

Layers:

| config.conf | config.AKUTEN |
|---|---|
| `animation_type_open` | `open` |
| `animation_type_close` | `close` |
| `noblur` | `blur` |
| `noanim` | `animate` |
| `noshadow` | `shadow` |

Workspaces:

| config.conf | config.AKUTEN |
|---|---|
| `layout_name` | `layout` |
| `monitor_name` | `monitor` |
| `no_render_border` | `border` |
| `no_hide` | `always.shown` |

</details>

---

## If Something Does Not Work

NaitreHUD skips lines that it does not understand. `hud-msg verify` lists them, with file and line, as of the last start or reload:

```text
Error: /home/you/.config/naitre/config.AKUTEN:12: unknown action "clos"
```

| Problem | Look at |
|---|---|
| Nothing of the file is used | Is it `~/.config/naitre/config.AKUTEN`? The first line of `hud-msg verify` shows which files were read |
| One option does nothing | Does its name have a dot? `!:=border=2=:!` is only a variable |
| A whole block is missing | Does it end with `>:!` on a line of its own? Does a later block have the same name? |
| A function does nothing | Does something refer to it? Only a reference runs it. Is its program installed? |
| A text is read as an option | Put `!:=` in `` `backticks` `` when you only want to write about it |
| A change needs a new login | The background color, XWayland, explicit sync and HDR are only read at the start |

There is no way to lock yourself out: `Ctrl + Alt + F2` always leads to a text console.
