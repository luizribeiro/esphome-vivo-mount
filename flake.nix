{
  description = "Development shell for esphome-vivo-mount";
  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
    git-hooks = {
      url = "github:cachix/git-hooks.nix";
      inputs.nixpkgs.follows = "nixpkgs";
    };
  };
  outputs =
    { nixpkgs, git-hooks, ... }:
    let
      each = nixpkgs.lib.genAttrs [
        "aarch64-darwin"
        "x86_64-darwin"
        "aarch64-linux"
        "x86_64-linux"
      ];
      checks = each (system: {
        pre-commit = git-hooks.lib.${system}.run {
          src = ./.;
          hooks = {
            check-merge-conflicts.enable = true;
            end-of-file-fixer.enable = true;
            trim-trailing-whitespace.enable = true;
            ruff.enable = true;
            ruff-format.enable = true;
            clang-format.enable = true;
            nixfmt.enable = true;
            protocol = {
              enable = true;
              name = "Check protocol and remote learning";
              entry = "${
                nixpkgs.legacyPackages.${system}.stdenv.cc
              }/bin/c++ -std=c++17 -I. -fsyntax-only tests/protocol.cpp";
              files = "^(components/vivo_mount/protocol.h|tests/protocol.cpp)$";
              pass_filenames = false;
            };
          };
        };
      });
    in
    {
      inherit checks;
      devShells = each (
        system:
        let
          pkgs = nixpkgs.legacyPackages.${system};
        in
        {
          default = pkgs.mkShell {
            inherit (checks.${system}.pre-commit) shellHook;
            packages = [
              pkgs.uv
              pkgs.python313
              pkgs.git
            ]
            ++ checks.${system}.pre-commit.enabledPackages;
            UV_PYTHON = "${pkgs.python313}/bin/python3";
          };
        }
      );
    };
}
