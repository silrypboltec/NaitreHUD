{
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
    flake-parts.url = "github:hercules-ci/flake-parts";
    scenefx = {
      url = "github:wlrfx/scenefx";
      inputs.nixpkgs.follows = "nixpkgs";
    };
    # only for naitre-hdr, which needs wlroots 0.20
    nixpkgs-hdr.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs = {
    self,
    flake-parts,
    ...
  } @ inputs:
    flake-parts.lib.mkFlake {inherit inputs;} {
      imports = [
        inputs.flake-parts.flakeModules.easyOverlay
      ];

      flake = {
        hmModules.naitre = import ./nix/hm-modules.nix self;
        nixosModules.naitre = import ./nix/nixos-modules.nix self;
      };

      perSystem = {
        config,
        pkgs,
        ...
      }: let
        inherit (pkgs) callPackage ;
        system = pkgs.stdenv.hostPlatform.system;
        naitre-hdr = inputs.nixpkgs-hdr.legacyPackages.${system}.callPackage ./nix/naitre-hdr.nix {
          inherit (pkgs) tesseract grim wl-clipboard;
        };
        naitre = callPackage ./nix {
          inherit naitre-hdr;
          inherit (inputs.scenefx.packages.${system}) scenefx;
        };
        shellOverride = old: {
          nativeBuildInputs = old.nativeBuildInputs ++ [];
          buildInputs = old.buildInputs ++ [];
        };
      in {
        packages.default = naitre;
        overlayAttrs = {
          inherit (config.packages) naitre;
        };
        packages = {
          inherit naitre naitre-hdr;
        };
        # without naitre-hdr, which would be rebuilt for each change
        devShells.default = (naitre.override {naitre-hdr = null;}).overrideAttrs shellOverride;
        devShells.hdr = naitre-hdr.overrideAttrs shellOverride;
        formatter = pkgs.alejandra;
      };
      systems = [
        "x86_64-linux"
        "aarch64-linux"
      ];
    };
}
