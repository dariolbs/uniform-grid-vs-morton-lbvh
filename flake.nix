{
  description = "PPC project paper and presentation toolchain";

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
        ps.acmart ps.beamer ps.beamertheme-metropolis ps.booktabs ps.caption
        ps.fira ps.multirow ps.pgfopts
        ps.amsmath ps.amscls ps.etoolbox ps.iftex ps.microtype ps.geometry ps.xkeyval
        ps.environ ps.trimspaces ps.comment ps.xstring
        ps.libertine ps.newtx ps.inconsolata ps.psnfss
        ps.preprint ps.ncctools ps.pbalance ps.ifmtarg
        ps.framed ps.totpages ps.zref ps.hyperxmp ps.draftwatermark
        ps.latexmk
      ]);
    in {
      # Toolchain only. LaTeX intermediates go to ./latex-build and PDFs to
      # ./result; there is intentionally no `nix build` package, so ./result
      # stays a real directory rather than a store symlink.
      devShells.${system}.default = pkgs.mkShell {
        packages = [ tex ];
      };
    };
}
