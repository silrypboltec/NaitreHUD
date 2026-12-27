# The build that naitre starts for `hdr=1`, see src/hdr/hdr.h. Its libraries come
# from nixpkgs-hdr; the programs it runs are those of the normal build.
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
  libxcb-wm,
  xwayland,
  meson,
  ninja,
  wlroots_0_20,
  tesseract,
  grim,
  wl-clipboard,
  enableXWayland ? true,
  debug ? false,
}:
stdenv.mkDerivation {
  pname = "naitre-hdr";
  version = "nightly";

  src = builtins.path {
    path = ../.;
    name = "source";
  };

  mesonFlags = [
    (lib.mesonBool "hdr" true)
    (lib.mesonEnable "xwayland" enableXWayland)
    (lib.mesonBool "asan" debug)
    (lib.mesonOption "tesseract" (lib.getExe (tesseract.override {enableLanguages = ["eng"];})))
    (lib.mesonOption "grim" (lib.getExe grim))
    (lib.mesonOption "wl-copy" (lib.getExe' wl-clipboard "wl-copy"))
  ];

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
      wlroots_0_20
    ]
    ++ lib.optionals enableXWayland [
      libX11
      libxcb-wm
      xwayland
    ];

  meta = {
    mainProgram = "naitre-hdr";
    description = "NaitreHUD with HDR output, started by naitre";
    homepage = "https://github.com/nixpup/NaitreHUD";
    license = lib.licenses.gpl3Plus;
    platforms = lib.platforms.linux;
  };
}
