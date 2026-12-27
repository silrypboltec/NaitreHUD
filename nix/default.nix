{
  lib,
  libX11,
  libdrm,
  libinput,
  libvterm-neovim,
  libxcb,
  libxkbcommon,
  pango,
  pcre2,
  pixman,
  pkg-config,
  stdenv,
  wayland,
  wayland-protocols,
  wayland-scanner,
  xcbutilwm,
  xwayland,
  meson,
  ninja,
  scenefx,
  tesseract,
  grim,
  wl-clipboard,
  wlroots_0_19,
  libGL,
  enableXWayland ? true,
  debug ? false,
  naitre-hdr ? null, # started for the config option hdr=1
}:
stdenv.mkDerivation {
  pname = "naitre";
  version = "nightly";

  src = builtins.path {
    path = ../.;
    name = "source";
  };

  mesonFlags = [
    (lib.mesonEnable "xwayland" enableXWayland)
    (lib.mesonBool "asan" debug)
    (lib.mesonOption "tesseract" (lib.getExe (tesseract.override {enableLanguages = ["eng"];})))
    (lib.mesonOption "grim" (lib.getExe grim))
    (lib.mesonOption "wl-copy" (lib.getExe' wl-clipboard "wl-copy"))
  ] ++ lib.optional (naitre-hdr != null) (lib.mesonOption "naitre-hdr" (lib.getExe naitre-hdr));

  nativeBuildInputs = [
    meson
    ninja
    pkg-config
    wayland-scanner
  ];

  buildInputs =
    [
      libdrm
      libinput
      libvterm-neovim
      libxcb
      libxkbcommon
      pango
      pcre2
      pixman
      wayland
      wayland-protocols
      wlroots_0_19
      scenefx
      libGL
    ]
    ++ lib.optionals enableXWayland [
      libX11
      xcbutilwm
      xwayland
    ];

  # dms/Dux call `mmsg` for Mango's socket commands; hud-msg speaks the same ones.
  postInstall = ''
    ln -s hud-msg $out/bin/mmsg
  '' + lib.optionalString (naitre-hdr != null) ''
    ln -s ${lib.getExe naitre-hdr} $out/bin/naitre-hdr
  '';

  passthru = {
    providedSessions = ["naitre"];
  };

  meta = {
    mainProgram = "naitre";
    description = "A streamlined but feature-rich Wayland compositor";
    homepage = "https://github.com/nixpup/NaitreHUD";
    license = lib.licenses.gpl3Plus;
    maintainers = [];
    platforms = lib.platforms.unix;
  };
}
