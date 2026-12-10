#!/usr/bin/env python3
"""Make English-labelled copies of the report's SVG charts for the talk."""

from pathlib import Path
import sys


REPLACEMENTS = {
    "Tempo total vs. workers — 80 000 AABBs":
        "Total runtime vs. workers — 80,000 AABBs",
    "Grelha uniforme": "Uniform grid",
    "LBVH paralela": "Parallel LBVH",
    "Pontos: medianas das 11 repetições; eixo vertical logarítmico.":
        "Points: medians of 11 repetitions; logarithmic vertical axis.",
    "uniform": "Uniform",
    "clustered": "Clustered",
    "variable_size": "Variable size",
}


def main() -> None:
    if len(sys.argv) != 3:
        raise SystemExit("usage: prepare_figures.py SCALABILITY.svg OUTPUT_DIR")

    scalability, output_dir = map(Path, sys.argv[1:])
    output_dir.mkdir(parents=True, exist_ok=True)
    text = scalability.read_text(encoding="utf-8")
    for original, translated in REPLACEMENTS.items():
        text = text.replace(original, translated)
    (output_dir / "scalability-en.svg").write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()
