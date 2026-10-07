{
  description = "PPC paper — acmart/sigplan build";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};

      # Lean TeX Live set: base scheme plus exactly the packages the
      # template and acmart (sigplan, pdfLaTeX) pull in.
      tex = pkgs.texlive.combine {
        inherit (pkgs.texlive)
          scheme-basic
          acmart caption subcaption multirow array
          amsmath amscls etoolbox iftex microtype geometry xkeyval
          environ trimspaces comment
          libertine newtxmath zi4 pifont
          latexmk;
      };
    in {
      packages.${system}.default = pkgs.stdenvNoCC.mkDerivation {
        pname = "ppc-paper";
        version = "0.1.0";
        src = self;

        nativeBuildInputs = [ tex ];
        dontConfigure = true;

        buildPhase = ''
          export HOME="$TMPDIR"  # latexmk needs a real HOME inside the sandbox
          latexmk -pdf -interaction=nonstopmode template.tex
        '';

        installPhase = ''
          mkdir -p "$out"
          cp template.pdf "$out/paper.pdf"
        '';
      };

      devShells.${system}.default = pkgs.mkShell {
        packages = [ tex ];
      };
    };
}