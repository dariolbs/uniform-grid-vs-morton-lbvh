#!/usr/bin/env bash
#
# Generate a PDF for every LaTeX source in latex/ into ./result.
# ./result is a plain directory created by this script (not a Nix symlink).
#
# Run it directly (./build.sh); if latexmk is not on your PATH the script
# re-runs itself inside the project's Nix dev shell.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
self="$(readlink -f "${BASH_SOURCE[0]}")"
texdir="$root/latex"
outdir="$root/result"

if [[ ! -d "$texdir" ]]; then
  echo "error: $texdir does not exist" >&2
  exit 1
fi

# Fall back to the Nix dev shell when latexmk is unavailable.
if ! command -v latexmk >/dev/null 2>&1; then
  if [[ "${PPC_IN_NIX_SHELL:-0}" == "1" ]]; then
    echo "error: latexmk not found inside the Nix shell" >&2
    exit 1
  fi
  echo "latexmk not found; re-running inside the Nix dev shell..."
  exec nix develop "$root" --command env PPC_IN_NIX_SHELL=1 "$self" "$@"
fi

# ./result must be a real directory owned by this script, never a leftover
# Nix build symlink (writing through it would target the read-only store).
if [[ -L "$outdir" ]]; then
  echo "removing stale symlink $outdir"
  rm -f "$outdir"
fi
mkdir -p "$outdir"

cd "$texdir"
shopt -s nullglob
sources=(*.tex)

if (( ${#sources[@]} == 0 )); then
  echo "error: no .tex files in $texdir" >&2
  exit 1
fi

for src in "${sources[@]}"; do
  echo "==> $src"
  latexmk -pdf -interaction=nonstopmode "$src"
done

echo
echo "Generated PDFs in $outdir:"
ls -1 "$outdir"/*.pdf
