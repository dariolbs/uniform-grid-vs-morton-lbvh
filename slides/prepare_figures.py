#!/usr/bin/env python3
"""Make English-labelled copies of the report's SVG charts for the talk."""

from pathlib import Path
import sys


REPLACEMENTS = {
    "Tempo total vs. workers — 80 000 AABBs":
        "Total runtime vs. workers — 80,000 AABBs",
    "Distribuição dos tempos totais — 80 000 objetos":
        "Total runtime distribution — 80,000 objects",
    "Grelha uniforme": "Uniform grid",
    "LBVH paralela": "Parallel LBVH",
    "Pontos: medianas das 11 repetições; eixo vertical logarítmico.":
        "Points: medians of 11 repetitions; logarithmic vertical axis.",
    "Caixa: Q1–Q3; linha: mediana; whiskers: 1,5 × IQR; pontos: outliers. "
    "Eixo Y logarítmico; 11 repetições da mesma cena.":
        "Box: Q1–Q3; line: median; whiskers: 1.5 × IQR; points: outliers. "
        "Logarithmic Y axis; 11 repetitions of the same scene.",
    "uniform": "Uniform",
    "clustered": "Clustered",
    "variable_size": "Variable size",
}


def main() -> None:
    if len(sys.argv) != 4:
        raise SystemExit(
            "usage: prepare_figures.py SCALABILITY.svg BOXPLOTS.svg OUTPUT_DIR"
        )

    scalability, boxplots, output_dir = map(Path, sys.argv[1:])
    output_dir.mkdir(parents=True, exist_ok=True)
    for source, output_name in (
        (scalability, "scalability-en.svg"),
        (boxplots, "boxplots-80000-en.svg"),
    ):
        text = source.read_text(encoding="utf-8")
        for original, translated in REPLACEMENTS.items():
            text = text.replace(original, translated)
        (output_dir / output_name).write_text(text, encoding="utf-8")


if __name__ == "__main__":
    main()
