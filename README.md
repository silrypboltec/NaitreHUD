<h1>
  NaitreHUD <img src="naitre_logo.png" alt="Logo" width="96" align="absmiddle" /><br>
  <sub>A Wayland Compositor, Window Manager, and Advanced Desktop HUD</sub>
</h1>

Please note that this is the **bleeding** branch. It will carry all the latest features, and at a certain point replace all other branches and be the only existing branch - but right now it is the active development branch where, if your timing is really unfortunate, you may or may not get a broken version of NaitreHUD. This will never last longer than 30 minutes, and it is astronomically unlikely, but it can happen - so please be aware of that!

# Installation
## NixOS

<details>
<summary>Flake</summary>

Add the following to your `flake.nix`:
```nix
{
  description = "My Flake";
  inputs = {
    naitre = { # Add Naitre Flake Input Here
      url = "github:silrypboltec/NaitreHUD";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };
  outputs = inputs@{ self, nixpkgs, home-manager, naitre, ... }: # Add Naitre to Outputs List
    let
      system = "x86_64-linux";
    in {
      nixosConfigurations.HOSTNAME = nixpkgs.lib.nixosSystem {
        inherit system;
        specialArgs = {
          inherit inputs;
        };
        modules = [
          naitre.nixosModules.naitre # Add Naitre as a Module
          ({ config, pkgs, lib, ... }:
            home-manager = {
              extraSpecialArgs = {
                inherit inputs pkgs;
              };
              sharedModules = [
                inputs.naitre.hmModules.naitre # Add Naitre as Home-Manager Module
              ];
            };
            programs.naitre.enable = true; # Enable Naitre Program in configuration.nix Options
            services.displayManager.defaultSession = "naitre"; # Optional: Add Naitre as Default Display Manager Session
          );
        ];
      };
    };
}
```
</details>

<details>
<summary>Home-Manager</summary>

Configure NaitreHUD in your home-managers `home.nix` file (or wherever else you configure home-manager modules, options, and desktops):
```nix
{ inputs, pkgs, ... }:
let
  sessionVars = builtins.concatStringsSep " " [
    "PATH" "WAYLAND_DISPLAY" "DISPLAY" "XDG_CURRENT_DESKTOP" "XDG_SESSION_TYPE" "XDG_SESSION_DESKTOP"
    "MANGO_INSTANCE_SIGNATURE" "NAITRE_INSTANCE_SIGNATURE"
    "QT_QPA_PLATFORM" "QT_QPA_PLATFORMTHEME" "QT_WAYLAND_DISABLE_WINDOWDECORATION" "GDK_BACKEND"
    "MOZ_ENABLE_WAYLAND" "NIXOS_OZONE_WL" "ELECTRON_OZONE_PLATFORM_HINT" "OZONE_PLATFORM"
    "SDL_VIDEODRIVER" "_JAVA_AWT_WM_NONREPARENTING" "WINDOW_MANAGER"
  ];
  sessionBootstrap = pkgs.writeShellScript "naitre-session-bootstrap" ''
    exec > >(${pkgs.systemd}/bin/systemd-cat -t naitre-session) 2>&1
    set -x
    ${pkgs.dbus}/bin/dbus-update-activation-environment --systemd ${sessionVars}
    ${pkgs.systemd}/bin/systemctl --user import-environment ${sessionVars}
    ${pkgs.systemd}/bin/systemctl --user start naitre-session.target
  '';
in
{
  xdg.configFile."naitre/session.conf".text = ''
    exec-once=${sessionBootstrap}
    exec-once=nixmacs-wayland --fg-daemon
    exec-once=wl-paste --watch cliphist store
    exec-once=dex --autostart environment naitre
    exec-once=gammastep -l 52.520008:13.404954 -t 4000:4000
    exec-once=sway-audio-idle-inhibit
    exec=xwayland-satellite :0
  '';
  wayland.windowManager.naitre = {
    enable = true;
    akuma.enable = true;
    systemd = {
      enable = true;
      variables = [
        "PATH"
        "WAYLAND_DISPLAY"
        "DISPLAY"
        "XDG_CURRENT_DESKTOP"
        "XDG_SESSION_TYPE"
        "XDG_SESSION_DESKTOP"
        "MANGO_INSTANCE_SIGNATURE"
        "NAITRE_INSTANCE_SIGNATURE"
        "QT_QPA_PLATFORM"
        "QT_QPA_PLATFORMTHEME"
        "QT_WAYLAND_DISABLE_WINDOWDECORATION"
        "GDK_BACKEND"
        "MOZ_ENABLE_WAYLAND"
        "NIXOS_OZONE_WL"
        "ELECTRON_OZONE_PLATFORM_HINT"
        "OZONE_PLATFORM"
        "SDL_VIDEODRIVER"
        "_JAVA_AWT_WM_NONREPARENTING"
        "WINDOW_MANAGER"
        "XCURSOR_THEME"
        "XCURSOR_SIZE"
      ];
    };
    modularize = {
      enable = true;
      additional = "source=~/.config/naitre/session.conf";
    };
    scripts = {
      exit.enable = false;
      pavucontrol = {
        enable = false;
        keybind = "SUPER,a";
      };
      vicinaeDmenuRun.enable = false;
    };
  };
}
```
</details>

<details>
<summary>Other Distributions</summary>

To set up the build process and build the NaitreHUD, run the following commands from inside the NaitreHUD Directory:
```sh
meson setup build
ninja -C build
```
If you've installed all the necessary dependencies (See Nix Files for Dependency List), this should build you the `./naitre` binary inside the `./build/` directory (`./build/naitre`). For Display Manager configuration please see the Nix Files and the included `naitre.desktop` File.
</details>

# New Features
## Vertical Stacking

https://github.com/user-attachments/assets/bdb1e069-e455-42b9-9dd2-b38dd7a55905

This build of MangoWC supports *vertical stacking* within the *scroller* layout, similar to how the Niri Wayland Compositor and Window Manager works. This means by binding the following actions in your `~/.config/naitre/config.conf`:
```
bind=Alt,comma,scroller_stack_left
bind=Alt,period,scroller_stack_right
```
You can automatically split/resize the window to the left (or right) of the currently selected window, and then move/tile the currently selected window below the window to its left (or right) via the `scroller_stack_left` (or `*_right`) option. Removing a window from a stack is triggered by invoking the action to stack in the opposite direction.

### Action Breakdown
1. `scroller_stack_left` - Enter new stack (or exit existing stack) with existing window to the left.
2. `scroller_stack_right` - Enter new stack (or exit existing stack) with existing window to the right.

## Infinite Layout

https://github.com/user-attachments/assets/1ed377ed-ae20-4f88-ab3d-c16b1a2393e1

Similar to what the [hevel](https://git.sr.ht/~dlm/hevel/) Wayland Window Manager does, the NaitreHUD includes a layout called *"infinite"*, which allows the user to place windows anywhere on a virtually infinite desktop, and navigate the layout/move the view easily via keybinds.

To use the layout simple choose a workspace to turn into an *"infinite"* workspace, like so:
```
tagrule=id:3,layout_name:infinite
```

And then configure the necessary keybinds:
```
axisbind=Alt,UP,infinite_pan
axisbind=Alt,UP,infinite_zoom
mousebind=Alt,btn_left+btn_right,infinite_pan
bind=Alt,c,infinite_center
bind=Alt+Shift,c,infinite_call_window
bind=Alt+Shift,z,infinite_zoom_reset
bind=Alt,m,infinimap
```

### Action Breakdown
1. `infinite_pan` - Pan the canvas.
   - `axisbind`: modifier + two-finger touchpad scroll. The direction field is ignored. A mouse wheel pans too, unless `infinite_zoom` has the same modifier.
   - `mousebind`: hold the button or buttons and move the mouse.
2. `infinite_zoom` - Zoom the canvas (0.1x to 4x) around the cursor.
   - `axisbind`: modifier + two-finger pinch, or modifier + mouse wheel. The direction field is ignored.
   - `mousebind` or `bind`: zoom by the given number of 10% steps, e.g. `mousebind=Alt,btn_extra,infinite_zoom,+1` and `mousebind=Alt,btn_side,infinite_zoom,-1`.
3. `infinite_center` - Move and center the users desktop view on the currently selected window.
4. `infinite_call_window` - Move the focused window to the center of the current view. New windows on an infinite workspace also spawn at the view center.
5. `infinite_zoom_reset` - Set the zoom back to 1x. The center of the view stays where it is.
6. `infinimap` - Toggle a translucent minimap (bottom-right) of all windows on the canvas, with an outline of the current view.

Two buttons joined with `+` in a `mousebind` have to be held together, in either order. This works for every action and goes before the bindings of the single buttons. `infinite_pan` also undoes what the first button did to a window, so it can share its buttons with `moveresize`. On workspaces with another layout, mouse buttons bound to `infinite_pan` or `infinite_zoom` keep their other uses.

## Cell Prompts

Inspired by [Pipeworld](https://arcan-fe.com/2021/04/12/introducing-pipeworld/) for Arcan, every window can show a small numbered command prompt in its top-left corner, such as `brave[1]:` or `kitty[4]:`. Toggle the prompts on or off with:
```
bind=Alt,t,toggle_cell_prompt
```

While the prompts are visible, the keyboard goes to the prompt of the focused window. Click into a window (or press `Escape` in an empty prompt) to type into the window itself, and click a prompt to use it again. The colors follow `focuscolor` and `bordercolor`. Windows are numbered in the order they were opened, across all workspaces, and closing one closes the gap in the numbering.

By default the prompt floats over the contents of the window. With
```
cell_swallows_window=1
```
it becomes the title bar instead: part of the window's border, above the contents. In fullscreen there is no title bar, and the prompt only shows up while you type in it.

### Keys
- `Up`/`Down` - Go back and forth through everything entered before, in any prompt.
- `Tab` - Accept the highlighted suggestion. `Shift+Tab` highlights the next one, and `Tab` in an empty prompt lists all commands.
- `Ctrl+C`/`Ctrl+V` - Copy the output next to the prompt, or the typed text if there is none, and paste.
- `Escape` - Stop a running command, or leave an empty prompt.

### Commands
Every command has the form `name(arguments)`, and commands that give text can be used as arguments of others.
1. `calc(1+1*(4*5))` - Calculate. Supports `+ - * / %`, decimals and parentheses. Commands inside are replaced by their text: `calc(stdin * 2)`.
2. `read` - Extract the text visible in the window into a box next to the prompt, which can be dragged and dropped into any application that accepts text. Uses OCR, so it requires [tesseract](https://github.com/tesseract-ocr/tesseract) with English data (included in the Nix package).
	- `read(2)` - The text of cell 2 instead, from anywhere.
	- `read(region)` - Only a rectangle you draw with the mouse. `Escape` cancels.
	- `read(selection)` - The text selected in the window. Not OCR, but the application has to support the primary selection (middle-click paste).
	- `read(2, region)` and `read(2, selection)` - The same for cell 2.
3. `string(Hello World)` - Text as it is, without quotes. `\n` is Return, `\t` is Tab, and `\(` `\)` are parentheses without a counterpart. `"Hello World"` is the same.
4. `type(2, string(Hello World))` - Type text into window 2, or append it to block 2 (see below). Further arguments are added to the text: `type(2, string(Sum: ), calc(1+2))`. Every line break in the text presses Return.
5. `!(ls ~ | sort)` - Run a shell command and take its output. Quotes work as in any shell.
6. `pipe(...)` - Send text through any number of shell commands. The first argument may also be a cell number or a shell command. If the last argument is a cell number, the output is typed into that window, or replaces the text of that block:
```
pipe(read(region), !(figlet))
pipe(1, !(tr '[:lower:]' '[:upper:]'))
pipe(!(ls ~), !(sort -r), !(head), 2)
type(2, pipe(read(1), !(grep -E "SKILL"), !(awk '{print $2}')))
```
7. `launch(!(firefox --private-window))` - Start any program inside the cell (see below).
8. `filter(invert)` - Recolor the window: `monochrome`, `invert`, `red`, `green` or `blue`. Repeating the command restores the original colors.
9. `capture` - Copy a screenshot of the entire screen (all monitors) to the clipboard. Requires [grim](https://gitlab.freedesktop.org/emersion/grim) and [wl-clipboard](https://github.com/bugaevc/wl-clipboard) (included in the Nix package).
	- `capture(region)` - Only a rectangle you draw with the mouse, anywhere on the screen. `Escape` cancels.
	- `capture(1, full, save)` - Only the contents of cell 1, even if something covers it. An active filter is included. The second argument is `full` or `region`, the third is `clipboard`, or `save` for a file in `$HOME` named `<application>-<date>-<random id>.png`.
10. `recover` - Bring back the window that `launch` replaced. Repeating it goes through all of them in order.
11. `zoom(1.25)` - Scale the contents of this window only, from `0.5` to `3.0`, as if its display had that scale. The window keeps its size, unless the application does not allow it. `zoom(1)` is the normal size. X11 applications get blurry, and their menus are not scaled.
12. `exit` - Close the window. `exit(2)` closes cell 2.

A running command is stopped with `Escape`. Output is limited to 1 MiB. Inside `pipe` and `launch`, `"command"` is the same as `!(command)`.

### Commands From a Terminal
`hud-msg cell` runs a command as if it was entered in the prompt of the focused window, whether or not the prompts are visible. It waits for the end, prints the resulting text, and fails with the error message if there is one. Without a focused window, a new prompt is opened.
```
hud-msg cell 'read(2, region)' > text.txt
```
This also works for key bindings:
```
bind=NONE,Print,spawn,hud-msg cell capture
bind=SHIFT,Print,spawn,hud-msg cell capture(region)
```

### Launching Inside a Cell
- From a prompt without a window, the new window grows out of the prompt and takes over its number.
- From the prompt of a window, the new window replaces it. The old one keeps running and is shown as a small gray preview, which can be dragged around. `recover` swaps them, and closing the new window brings the old one back.
- Interactive programs without a window, such as `launch(!(fish))` or `launch(!(vim))`, open as a terminal block of 80x24 characters. Click into it to type, and use `Ctrl+Shift+C`/`Ctrl+Shift+V` to copy and paste. Its prompt takes the usual commands, and the mouse wheel scrolls back.

### Prompts Without a Window
```
bind=Alt,n,new_cell_prompt
```
This opens a prompt of its own, whether or not the other prompts are visible. It has a number and takes all commands, e.g. to launch applications. Drag its title to move it, and close it with `exit`.

### Blocks
Right-click an output box to turn it into a block: a small window of its own, with a number and a prompt that takes the same commands as any other window.
- It starts attached to the bottom of the window it came from. Drag its title to move it anywhere.
- `[-]` / `[+]` in the title collapses and expands it, and the mouse wheel scrolls long text.
- Drag its text into applications as often as you like, or use its number in other commands.
- It stays visible when the prompts are toggled off. `exit` in its prompt closes it.

### Key Bindings at a Glance
```
bind=Alt+Shift,i,keymap
```
This opens a block that lists all your key, mouse, scroll and swipe bindings, by the names of their blocks in `config.AKUTEN`, or as written in `config.conf`. Press the keys again to close it, or `Escape` while it is focused.
- Scroll with the mouse wheel, `Up`/`Down`, `Page Up`/`Page Down`, `Home` and `End`.
- It shows the bindings that are in use. After editing the configuration, reload it and open the list again.

### Links
Hold `Shift` and drag with the left mouse button from one cell to another to link them. A dashed line moves from the first to the second, and the output of every command run in the first now goes into the prompt of the second. `Shift`+click the first cell to remove the link. A cell sends to one other cell, but can receive from several.

If the receiving prompt contains a command that uses `stdin`, the prompt is left alone and the text is only stored as `stdin`, to be used when you run the command:
```
pipe(stdin, !(sort -u))
type(3, string(Result: ), stdin)
```

## Hiding Windows From Screen Capture

https://github.com/user-attachments/assets/9f73f566-383e-4abf-b47f-82aa09d031f9

Modeled on Mango's feature of the name **Shield** (`shield_when_capture`), also available as a config alias, all though `isprivate` is the preferred/intended option. A window rule can cover a window with an opaque black rect whenever a capture client is active:
```
windowrule=appid:org.kde.dolphin,isprivate:1
# or alternatively using 'shield_when_capture':
# windowrule=appid:org.kde.dolphin,shield_when_capture:1
```

### Screenshots
Matching windows work and appear as expected on your screen, until a screenshot tool tries to capture them, or a screen capture of any sort is initiated/resolved, in which case the window(s) will appear entirely blacked out.

### Screenshares
While a screenshare is running, matching windows are black, **on your screen too**, because the shield is part of the scene that gets captured. It is removed again when the screenshare ends. Active captures are detected by counting live `ext-image-copy-capture` sessions, `wlr-screencopy` frames and `wlr-export-dmabuf` frames. Not covered: popups of shielded windows, and layer-shell surfaces (no layerrule yet).

## Stacker Looping
In your `~/.config/naitre/config.conf`, there is now a new option called `stacker_loop` that can be set to either `1` (true/enable) or `0` (false/disable), which looks like this:
```
stacker_loop=1
```
This option, when enabled, allows you to, when invoking either `scroller_stack_left` with no window left of the currently selected one or vice versa for `scroller_stack_right`, to loop around all windows to the other end and create a stack there.

So invoking `scoller_stack_left` on the selected leftmost window on your desktop, while `stacker_loop=1` is in your config, will move the window all the way to the right of all present windows, and create a new stack with the last window present all the way to the right.

## Pointer Speed per Device
`accel_profile` (`flat` or `adaptive`) and `accel_speed` (`-1.0` to `1.0`) in your `~/.config/naitre/config.conf` apply to all pointer devices. A `devicerule` replaces them for a single one:
```
accel_profile=flat
accel_speed=0
devicerule=name:Synaptics TM2722-001,accel_profile:adaptive,accel_speed:0.3
devicerule=name:TPPS/2 IBM TrackPoint,accel_speed:-0.4
devicerule=name:MX Master,accel_profile:flat,accel_speed:-0.8
```
- `name` is the device name shown by `sudo libinput list-devices`, or a part of it. It is a case-sensitive regular expression, as in `windowrule`: put a `\` before characters such as `(` or `+`, and write `.` in place of a comma.
- An option missing from the rule keeps its global value. If several rules match a device, the last one wins.
- Rules also apply to devices connected later, and `reload_config` applies changes right away.

## HDR
> Experimental, and not yet confirmed on a real HDR monitor.

Turn it on in your `~/.config/naitre/config.conf`, then log out and in again (reloading is not enough):
```
hdr=1
```
In `config.AKUTEN` it is `!:=system.hdr=on=:!`.

The library that draws NaitreHUD's effects (scenefx) cannot output HDR. With `hdr=1`, `naitre` therefore starts `naitre-hdr`, a second build that is installed along with it and draws with Vulkan instead. Without `hdr=1` nothing changes.

- **Monitors that support HDR** (BT.2020 colors and PQ) are switched to it with 10 bits per color. All others stay as they are, and normal windows keep their normal colors.
- **Not available with `hdr=1`**, on any monitor: blur, shadows, and the cell command `filter` for windows. Rounded corners, transparency and animations work, but transparent windows look a little lighter.
- **Without a usable Vulkan driver** NaitreHUD starts as usual, without HDR.
- **Screenshots** of an HDR monitor can have wrong colors, because most tools do not know about HDR.
- Programs have to support HDR themselves, for example `mpv --vo=gpu-next --target-colorspace-hint`.

To see what happened, look for lines with `hdr:` in the output of `naitre -d`.

Installing without Nix: the second build needs wlroots 0.20, and `naitre` looks for it in your `PATH`.
```sh
meson setup build-hdr -Dhdr=true && ninja -C build-hdr install
```

## Checking the Configuration
`hud-msg verify` lists the files that NaitreHUD read when it started or last reloaded, with the mistakes in them, and fails if there are any. Reload first if you changed something since.
```
$ hud-msg verify
Loaded /home/you/.config/naitre/config.AKUTEN
Error: /home/you/.config/naitre/config.AKUTEN:12: unknown action "clos"
1 error
```
`hud-msg get all-layers` shows the current layout of every workspace, by the symbols of the layouts. With several monitors, each has a block of its own, such as `layouts_DP_1`.
```
$ hud-msg get all-layers
;; AKUTEN 1
!:< layouts:workspaces
  1..7 -> S
  8    -> VS
  9    -> INF
>:!
```

## Akuma Tenshi Configuration
> Experimental. `config.conf` keeps working exactly as before.

NaitreHUD can read a second configuration format, written like an Akuma Tenshi (`.AKUTEN`) document. Turn it on in Home Manager:
```nix
wayland.windowManager.naitre.akuma = {
  enable = true;
  # Optional. Without it, write ~/.config/naitre/config.AKUTEN yourself.
  settings = builtins.readFile ./config.AKUTEN;
};
```
`~/.config/naitre/config.AKUTEN` is then read instead of `config.conf`. If it cannot be read, `config.conf` is used. `naitre -c FILE` always expects the `config.conf` format. [`config.AKUTEN`](config.AKUTEN) in this repository has the same settings as the default `config.conf` and is a good file to start from.

```
;; AKUTEN 1
# My desktop
Text like this is ignored, so you can take notes. These are settings:

!:=terminal=kitty=:!
!:=border.width=2=:!
!:=color.focused=#ff2a54=:!
!:.scroller.presets=0.5, 0.8, 1.0.:!

!:< programs:keys
  ;; a comment
  Alt + Return       -> run $terminal
  Alt + Shift + q    -> close
  Alt + 1..9         -> workspace 1..9
  Alt + Shift + 1..9 -> move to workspace 1..9
>:!

!:< games:windows
  app=steam, title=Friends -> float, workspace=3, opacity.focused=0.9
>:!
```

**[The config.AKUTEN Handbook](AKUTEN.md)** explains the format step by step and lists every block, action and option with its default, along with the old names from `config.conf`.

# Credits
Originally, this was a fork of the [MangoWC](https://github.com/mangowm/mango) Wayland Compositor and Window Manager, with a few added features and changes made to it, that I found to be useful, necessary, or wanted but were missing at the time. All credit to the base code that was used first, and any other re-used or re-purposed code goes to the creator of [MangoWC](https://github.com/mangowm/mango) [DreamMaoMao](https://github.com/DreamMaoMao).

Most of this projects development these days (24th December, 2026), and most development henceforth is done by/in cooperation with [Claude](https://claude.com/product/overview) and possibly other AI Agents and Tools. Most notable other AI's (outside of **Claude**), that have been used for NaitreHUD before were: [Grok](https://grok.com/product/grok), and [Nemotron 3 Ultra 550b-a55b Free](https://openrouter.ai/nvidia/nemotron-3-ultra-550b-a55b:free).

Additionally, a few ideas were sourced from, or in the broadest sense, inspired by:
- Infinite Layout: [hevel](https://sr.ht/~dlm/hevel/) at [derive](https://ports.derivelinux.org/ports/wl/hevel/)
- Cell/Frame Manipulation (TBA): [PipeWorld](https://github.com/letoram/pipeworld) for [Arcan](https://arcan-fe.com/)
