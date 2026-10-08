{
  description = "PPC paper — acmart/sigplan build";

  inputs.nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";

  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      pkgs = nixpkgs.legacyPackages.${system};

      # Lean TeX Live environment. Current TeX Live merged some packages,
      # and acmart declares NO deps in tlpdb, so it's assembled explicitly:
      #   caption   -> also ships subcaption.sty
      #   newtx     -> also ships newtxmath (acmart math fonts)
      #   inconsolata -> ships the zi4 Type-1 fonts acmart uses for \tt
      #   psnfss    -> ships pifont, helvet, courier, mathptmx, times
      #   preprint  -> ships balance.sty
      #   ncctools  -> ships manyfoot.sty
      tex = pkgs.texliveSmall.withPackages (ps: [
        ps.acmart ps.caption ps.multirow
        ps.amsmath ps.amscls ps.etoolbox ps.iftex ps.microtype ps.geometry ps.xkeyval
        ps.environ ps.trimspaces ps.comment ps.xstring
        ps.libertine ps.newtx ps.inconsolata ps.psnfss
        ps.preprint ps.ncctools ps.pbalance ps.ifmtarg
        ps.framed ps.totpages ps.zref ps.hyperxmp ps.draftwatermark
        ps.latexmk
      ]);
    in {
      packages.${system}.default = pkgs.stdenvNoCC.mkDerivation {
        pname = "ppc-paper";
        version = "0.1.0";
        src = self;

        nativeBuildInputs = [ tex ];
        dontConfigure = true;

        buildPhase = ''
          export HOME="$TMPDIR"  # latexmk needs a real HOME inside the sandbox
          root="$PWD"
          cd "$root/latex"
          for f in *.tex; do
            latexmk -pdf -interaction=nonstopmode "$f"
          done
          cd "$root"
        '';

        installPhase = ''
          mkdir -p "$out"
          cp latex/build/*.pdf "$out"/
        '';
      };

      devShells.${system}.default = pkgs.mkShell {
        packages = [ tex ];
      };
    };
}