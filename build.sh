#!/usr/bin/env bash
#
# Generate a PDF for every LaTeX source in latex/.
# Output lands in latex/build/ (see latex/.latexmkrc).
#
# Run it directly (./build.sh); if latexmk is not on your PATH the script
# re-runs itself inside the project's Nix dev shell.
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
self="$(readlink -f "${BASH_SOURCE[0]}")"
texdir="$root/latex"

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
echo "Generated PDFs:"
ls -1 "$texdir/build"/*.pdf
