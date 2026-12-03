#!/usr/bin/env python3
"""Reproduce descriptive summaries, paired tests, and SVG plots from the CSV."""

from __future__ import annotations

import argparse
import csv
import hashlib
import math
import random
import statistics
from collections import Counter, defaultdict
from pathlib import Path


THREADS = (1, 4, 8, 16)
SCENES = ("uniform", "clustered", "variable_size")
SIZES = (10_000, 40_000, 80_000)
IMPLEMENTATIONS = ("uniform_grid", "morton_lbvh", "morton_bvh_sequential")
TIMING_COLUMNS = ("total_ms", "profiled_total_ms")
REQUIRED_COLUMNS = {
    "scene",
    "n",
    "implementation",
    "threads",
    "repetition",
    "seed",
    "pair_count",
    *TIMING_COLUMNS,
}


def quantile(values: list[float], probability: float) -> float:
    """Linear-interpolated quantile; input must be nonempty and sorted."""
    if len(values) == 1:
        return values[0]
    position = (len(values) - 1) * probability
    lower = math.floor(position)
    upper = math.ceil(position)
    fraction = position - lower
    return values[lower] * (1.0 - fraction) + values[upper] * fraction


def nearest_rank(values: list[float], probability: float) -> float:
    """Nearest-rank quantile used in the descriptive summary table."""
    ordered = sorted(values)
    return ordered[max(0, math.ceil(probability * len(ordered)) - 1)]


def load_rows(path: Path) -> list[dict[str, str]]:
    with path.open(newline="", encoding="utf-8") as source:
        reader = csv.DictReader(source)
        if reader.fieldnames is None:
            raise ValueError(f"{path} has no CSV header")
        missing = REQUIRED_COLUMNS.difference(reader.fieldnames)
        if missing:
            raise ValueError(f"{path} is missing columns: {sorted(missing)}")
        rows = list(reader)

    if not rows:
        raise ValueError(f"{path} contains no measurements")

    seen: set[tuple[str, int, str, int, int]] = set()
    groups: dict[tuple[str, int, str, int], list[dict[str, str]]] = defaultdict(list)
    for row in rows:
        key = (
            row["scene"],
            int(row["n"]),
            row["implementation"],
            int(row["threads"]),
            int(row["repetition"]),
        )
        if key in seen:
            raise ValueError(f"duplicate measurement key: {key}")
        seen.add(key)
        for column in TIMING_COLUMNS:
            value = float(row[column])
            if not math.isfinite(value) or value <= 0.0:
                raise ValueError(f"invalid {column} in row {key}: {value}")
        groups[key[:4]].append(row)

    counts = {len(group) for group in groups.values()}
    if len(counts) != 1:
        raise ValueError(f"inconsistent repetition counts: {sorted(counts)}")
    repetitions = next(iter(counts))
    expected_groups = len(SCENES) * len(SIZES) * 9
    if len(groups) != expected_groups:
        raise ValueError(
            f"expected {expected_groups} scene/size/configuration groups, "
            f"found {len(groups)}"
        )
    expected_keys = {
        (scene, size, implementation, threads)
        for scene in SCENES
        for size in SIZES
        for implementation, configurations in (
            ("uniform_grid", THREADS),
            ("morton_lbvh", THREADS),
            ("morton_bvh_sequential", (1,)),
        )
        for threads in configurations
    }
    if set(groups) != expected_keys:
        absent = sorted(expected_keys.difference(groups))
        unexpected = sorted(set(groups).difference(expected_keys))
        raise ValueError(f"unexpected benchmark design; missing={absent}, extra={unexpected}")
    for group_key, group in groups.items():
        reps = sorted(int(row["repetition"]) for row in group)
        if reps != list(range(repetitions)):
            raise ValueError(f"non-contiguous repetitions in {group_key}: {reps}")

    return rows


def group_rows(rows: list[dict[str, str]]) -> dict[tuple[str, int, str, int], list[dict[str, str]]]:
    groups: dict[tuple[str, int, str, int], list[dict[str, str]]] = defaultdict(list)
    for row in rows:
        key = (
            row["scene"],
            int(row["n"]),
            row["implementation"],
            int(row["threads"]),
        )
        groups[key].append(row)
    for group in groups.values():
        group.sort(key=lambda row: int(row["repetition"]))
    return groups


def write_descriptive_summary(
    output: Path, groups: dict[tuple[str, int, str, int], list[dict[str, str]]]
) -> None:
    columns = [
        "scene",
        "n",
        "implementation",
        "threads",
        "repetitions",
        "total_q1_ms",
        "total_median_ms",
        "total_q3_ms",
        "total_min_ms",
        "total_max_ms",
        "profiled_median_ms",
    ]
    with output.open("w", newline="", encoding="utf-8") as destination:
        writer = csv.DictWriter(destination, fieldnames=columns)
        writer.writeheader()
        for key in sorted(groups):
            scene, size, implementation, threads = key
            total = [float(row["total_ms"]) for row in groups[key]]
            profiled = [float(row["profiled_total_ms"]) for row in groups[key]]
            writer.writerow(
                {
                    "scene": scene,
                    "n": size,
                    "implementation": implementation,
                    "threads": threads,
                    "repetitions": len(total),
                    "total_q1_ms": f"{nearest_rank(total, 0.25):.6f}",
                    "total_median_ms": f"{statistics.median(total):.6f}",
                    "total_q3_ms": f"{nearest_rank(total, 0.75):.6f}",
                    "total_min_ms": f"{min(total):.6f}",
                    "total_max_ms": f"{max(total):.6f}",
                    "profiled_median_ms": f"{statistics.median(profiled):.6f}",
                }
            )


def average_ranks(values: list[float]) -> list[float]:
    order = sorted(range(len(values)), key=lambda index: values[index])
    ranks = [0.0] * len(values)
    start = 0
    while start < len(order):
        end = start + 1
        while end < len(order) and values[order[end]] == values[order[start]]:
            end += 1
        average = ((start + 1) + end) / 2.0
        for index in order[start:end]:
            ranks[index] = average
        start = end
    return ranks


def exact_signed_rank_p(differences: list[float]) -> tuple[float, float]:
    """Two-sided exact sign-flip p-value, conditional on nonzero differences."""
    nonzero = [difference for difference in differences if difference != 0.0]
    if not nonzero:
        return 1.0, 0.0
    ranks = average_ranks([abs(difference) for difference in nonzero])
    # Doubling average ranks yields integer weights, including tied ranks.
    weights = [round(2.0 * rank) for rank in ranks]
    positive = sum(weight for weight, difference in zip(weights, nonzero) if difference > 0)
    total = sum(weights)
    distribution = Counter({0: 1})
    for weight in weights:
        updated = Counter(distribution)
        for subtotal, count in distribution.items():
            updated[subtotal + weight] += count
        distribution = updated
    observed_distance = abs(2 * positive - total)
    extreme = sum(
        count
        for subtotal, count in distribution.items()
        if abs(2 * subtotal - total) >= observed_distance
    )
    p_value = extreme / (2 ** len(weights))
    positive_rank_sum = sum(
        rank for rank, difference in zip(ranks, nonzero) if difference > 0
    )
    negative_rank_sum = sum(
        rank for rank, difference in zip(ranks, nonzero) if difference < 0
    )
    rank_biserial = (positive_rank_sum - negative_rank_sum) / sum(ranks)
    return p_value, rank_biserial


def holm_adjust(p_values: list[float]) -> list[float]:
    order = sorted(range(len(p_values)), key=lambda index: p_values[index])
    adjusted = [1.0] * len(p_values)
    running_max = 0.0
    count = len(p_values)
    for rank, index in enumerate(order):
        candidate = min(1.0, (count - rank) * p_values[index])
        running_max = max(running_max, candidate)
        adjusted[index] = running_max
    return adjusted


def bootstrap_speedup_interval(
    speedups: list[float], key: tuple[str, int, str, int], samples: int
) -> tuple[float, float]:
    digest = hashlib.sha256(repr(key).encode("utf-8")).digest()
    generator = random.Random(int.from_bytes(digest[:8], "big"))
    estimates = []
    count = len(speedups)
    for _ in range(samples):
        resample = [speedups[generator.randrange(count)] for _ in range(count)]
        estimates.append(statistics.median(resample))
    estimates.sort()
    return quantile(estimates, 0.025), quantile(estimates, 0.975)


def make_paired_tests(
    groups: dict[tuple[str, int, str, int], list[dict[str, str]]],
    bootstrap_samples: int,
) -> list[dict[str, str]]:
    tests: list[dict[str, str]] = []
    for scene in SCENES:
        for size in SIZES:
            for implementation, parallel_threads in (
                ("uniform_grid", THREADS[1:]),
                ("morton_lbvh", THREADS[1:]),
            ):
                baseline = groups[(scene, size, implementation, 1)]
                baseline_by_rep = {
                    int(row["repetition"]): float(row["total_ms"]) for row in baseline
                }
                for threads in parallel_threads:
                    parallel = groups[(scene, size, implementation, threads)]
                    parallel_by_rep = {
                        int(row["repetition"]): float(row["total_ms"])
                        for row in parallel
                    }
                    repetitions = sorted(set(baseline_by_rep) & set(parallel_by_rep))
                    speedups = [
                        baseline_by_rep[rep] / parallel_by_rep[rep]
                        for rep in repetitions
                    ]
                    log_speedups = [math.log(speedup) for speedup in speedups]
                    p_value, rank_biserial = exact_signed_rank_p(log_speedups)
                    key = (scene, size, implementation, threads)
                    lower, upper = bootstrap_speedup_interval(
                        speedups, key, bootstrap_samples
                    )
                    tests.append(
                        {
                            "scene": scene,
                            "n": str(size),
                            "implementation": implementation,
                            "baseline_threads": "1",
                            "parallel_threads": str(threads),
                            "paired_repetitions": str(len(repetitions)),
                            "median_paired_speedup": f"{statistics.median(speedups):.6f}",
                            "speedup_ci95_low": f"{lower:.6f}",
                            "speedup_ci95_high": f"{upper:.6f}",
                            "rank_biserial": f"{rank_biserial:.6f}",
                            "wilcoxon_exact_p": f"{p_value:.8g}",
                            "holm_p": "",
                            "interpretation": "speedup > 1 favours the parallel configuration",
                        }
                    )

    adjusted = holm_adjust([float(test["wilcoxon_exact_p"]) for test in tests])
    for test, p_value in zip(tests, adjusted):
        test["holm_p"] = f"{p_value:.8g}"
    return tests


def write_tests(output: Path, tests: list[dict[str, str]]) -> None:
    with output.open("w", newline="", encoding="utf-8") as destination:
        writer = csv.DictWriter(destination, fieldnames=list(tests[0]))
        writer.writeheader()
        writer.writerows(tests)


def svg_header(width: int, height: int, title: str) -> list[str]:
    return [
        '<?xml version="1.0" encoding="UTF-8"?>',
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" '
        f'viewBox="0 0 {width} {height}">',
        "<style>text{font-family:Arial,sans-serif;fill:#222} "
        ".muted{fill:#666;font-size:20px} .grid{stroke:#ddd;stroke-width:1} "
        ".axis{stroke:#333;stroke-width:1.2}</style>",
        f'<text x="{width / 2}" y="30" text-anchor="middle" font-size="24" '
        f'font-weight="bold">{title}</text>',
    ]


def write_scalability_plot(
    output: Path, groups: dict[tuple[str, int, str, int], list[dict[str, str]]]
) -> None:
    width, height = 1400, 500
    svg = svg_header(width, height, "Tempo total vs. workers — 80 000 AABBs")
    colors = {"uniform_grid": "#3569a8", "morton_lbvh": "#b14f36"}
    panel_width, panel_height = 390, 300
    panel_gap, x_margin = 55, 85
    top, bottom = 100, 400
    for panel, scene in enumerate(SCENES):
        x_left = x_margin + panel * (panel_width + panel_gap)
        x_right = x_left + panel_width
        svg.append(
            f'<text x="{(x_left + x_right) / 2}" y="88" text-anchor="middle" '
            f'font-size="20" font-weight="bold">{scene}</text>'
        )
        values = [
            float(row["total_ms"])
            for implementation in ("uniform_grid", "morton_lbvh")
            for threads in THREADS
            for row in groups[(scene, 80_000, implementation, threads)]
        ]
        log_min, log_max = math.log10(min(values)), math.log10(max(values))

        def y_coord(value: float) -> float:
            return bottom - (math.log10(value) - log_min) / (log_max - log_min) * panel_height

        x_positions = {
            threads: x_left + index * panel_width / (len(THREADS) - 1)
            for index, threads in enumerate(THREADS)
        }
        for tick in range(5):
            value = 10 ** (log_min + tick * (log_max - log_min) / 4)
            y = y_coord(value)
            svg.append(
                f'<line class="grid" x1="{x_left}" y1="{y:.1f}" '
                f'x2="{x_right}" y2="{y:.1f}"/>'
            )
            svg.append(
                f'<text class="muted" x="{x_left - 8}" y="{y + 4:.1f}" '
                f'text-anchor="end">{value:.2g}</text>'
            )
        svg.append(
            f'<line class="axis" x1="{x_left}" y1="{top}" '
            f'x2="{x_left}" y2="{bottom}"/>'
        )
        svg.append(
            f'<line class="axis" x1="{x_left}" y1="{bottom}" '
            f'x2="{x_right}" y2="{bottom}"/>'
        )
        for threads, x in x_positions.items():
            svg.append(
                f'<line class="grid" x1="{x:.1f}" y1="{top}" '
                f'x2="{x:.1f}" y2="{bottom}"/>'
            )
            svg.append(
                f'<text class="muted" x="{x:.1f}" y="{bottom + 19}" '
                f'text-anchor="middle">{threads}</text>'
            )
        for implementation in ("uniform_grid", "morton_lbvh"):
            points = []
            for threads in THREADS:
                times = [
                    float(row["total_ms"])
                    for row in groups[(scene, 80_000, implementation, threads)]
                ]
                points.append(
                    (x_positions[threads], y_coord(statistics.median(times)))
                )
            color = colors[implementation]
            svg.append(
                f'<polyline fill="none" stroke="{color}" stroke-width="2.5" '
                f'points="{" ".join(f"{x:.1f},{y:.1f}" for x, y in points)}"/>'
            )
            for x, y in points:
                svg.append(
                    f'<circle cx="{x:.1f}" cy="{y:.1f}" r="4" fill="{color}"/>'
                )
    legend_y = 55
    for x, implementation, label in (
        (500, "uniform_grid", "Grelha uniforme"),
        (760, "morton_lbvh", "LBVH paralela"),
    ):
        color = colors[implementation]
        svg.append(
            f'<line x1="{x}" y1="{legend_y}" x2="{x + 25}" y2="{legend_y}" '
            f'stroke="{color}" stroke-width="3"/>'
        )
        svg.append(
            f'<text x="{x + 32}" y="{legend_y + 5}" font-size="18">{label}</text>'
        )
    svg.append(
        '<text class="muted" x="675" y="475" text-anchor="middle" font-size="16">'
        "Pontos: medianas das 11 repetições; eixo vertical logarítmico.</text>"
    )
    svg.append("</svg>")
    output.write_text("\n".join(svg) + "\n", encoding="utf-8")


def write_boxplot(output: Path, groups: dict[tuple[str, int, str, int], list[dict[str, str]]]) -> None:
    width, height = 1400, 520
    svg = svg_header(width, height, "Distribuição dos tempos totais — 80 000 objetos")
    panel_width = 440
    labels = [
        ("uniform_grid", 1, "Grid 1"),
        ("uniform_grid", 4, "Grid 4"),
        ("uniform_grid", 8, "Grid 8"),
        ("uniform_grid", 16, "Grid 16"),
        ("morton_lbvh", 1, "LBVH 1"),
        ("morton_lbvh", 4, "LBVH 4"),
        ("morton_lbvh", 8, "LBVH 8"),
        ("morton_lbvh", 16, "LBVH 16"),
        ("morton_bvh_sequential", 1, "BVH seq."),
    ]
    palette = {"uniform_grid": "#4c8ed9", "morton_lbvh": "#d4744e",
               "morton_bvh_sequential": "#555"}
    for panel, scene in enumerate(SCENES):
        left = 55 + panel * (panel_width + 15)
        top, bottom = 65, 390
        svg.append(f'<text x="{left + panel_width / 2}" y="54" text-anchor="middle" '
                   f'font-size="15" font-weight="bold">{scene}</text>')
        all_values = [
            float(row["total_ms"])
            for impl, threads, _ in labels
            for row in groups[(scene, 80_000, impl, threads)]
        ]
        lo, hi = min(all_values), max(all_values)
        log_lo, log_hi = math.log10(lo), math.log10(hi)

        def y_coord(value: float) -> float:
            if log_hi == log_lo:
                return (top + bottom) / 2
            return bottom - (math.log10(value) - log_lo) / (log_hi - log_lo) * (bottom - top)

        for tick in range(5):
            value = 10 ** (log_lo + tick * (log_hi - log_lo) / 4)
            y = y_coord(value)
            svg.append(f'<line class="grid" x1="{left}" y1="{y:.1f}" '
                       f'x2="{left + panel_width}" y2="{y:.1f}"/>')
            svg.append(f'<text class="muted" x="{left - 5}" y="{y + 4:.1f}" '
                       f'text-anchor="end">{value:.2g}</text>')
        svg.append(f'<line class="axis" x1="{left}" y1="{top}" x2="{left}" y2="{bottom}"/>')
        svg.append(f'<line class="axis" x1="{left}" y1="{bottom}" '
                   f'x2="{left + panel_width}" y2="{bottom}"/>')
        slot = panel_width / len(labels)
        for index, (implementation, threads, label) in enumerate(labels):
            values = sorted(
                float(row["total_ms"])
                for row in groups[(scene, 80_000, implementation, threads)]
            )
            q1, median, q3 = (
                nearest_rank(values, 0.25),
                statistics.median(values),
                nearest_rank(values, 0.75),
            )
            iqr = q3 - q1
            whisker_low = min(value for value in values if value >= q1 - 1.5 * iqr)
            whisker_high = max(value for value in values if value <= q3 + 1.5 * iqr)
            x = left + slot * (index + 0.5)
            color = palette[implementation]
            svg.append(f'<line x1="{x:.1f}" y1="{y_coord(whisker_low):.1f}" '
                       f'x2="{x:.1f}" y2="{y_coord(whisker_high):.1f}" stroke="{color}"/>')
            svg.append(f'<line x1="{x - 5:.1f}" y1="{y_coord(whisker_low):.1f}" '
                       f'x2="{x + 5:.1f}" y2="{y_coord(whisker_low):.1f}" stroke="{color}"/>')
            svg.append(f'<line x1="{x - 5:.1f}" y1="{y_coord(whisker_high):.1f}" '
                       f'x2="{x + 5:.1f}" y2="{y_coord(whisker_high):.1f}" stroke="{color}"/>')
            box_top, box_bottom = y_coord(q3), y_coord(q1)
            svg.append(f'<rect x="{x - 8:.1f}" y="{box_top:.1f}" width="16" '
                       f'height="{max(1.0, box_bottom - box_top):.1f}" '
                       f'fill="{color}" fill-opacity="0.35" stroke="{color}"/>')
            svg.append(f'<line x1="{x - 8:.1f}" y1="{y_coord(median):.1f}" '
                       f'x2="{x + 8:.1f}" y2="{y_coord(median):.1f}" '
                       'stroke="#111" stroke-width="2"/>')
            for value in values:
                if value < whisker_low or value > whisker_high:
                    svg.append(f'<circle cx="{x:.1f}" cy="{y_coord(value):.1f}" '
                               f'r="2.5" fill="{color}"/>')
            svg.append(f'<text class="muted" transform="translate({x + 3:.1f},{bottom + 12}) '
                       f'rotate(55)" text-anchor="start">{label}</text>')
    svg.append('<text class="muted" x="700" y="500" text-anchor="middle">'
               "Caixa: Q1–Q3; linha: mediana; whiskers: 1,5 × IQR; pontos: outliers. "
               "Eixo Y logarítmico; 11 repetições da mesma cena.</text>")
    svg.append("</svg>")
    output.write_text("\n".join(svg) + "\n", encoding="utf-8")


def write_readme_summary(output: Path, tests: list[dict[str, str]], row_count: int) -> None:
    with output.open("w", encoding="utf-8") as destination:
        destination.write(
            "# Resumo automático da análise\n\n"
            f"- Medições analisadas: **{row_count}**.\n"
            "- Unidade de emparelhamento: repetição na mesma cena e tamanho.\n"
            "- Resultado primário: `total_ms`, medido sem instrumentação por fase.\n"
            "- Teste: Wilcoxon signed-rank exacto por inversão de sinais, "
            "aplicado aos log-rácios emparelhados.\n"
            "- Efeito: correlação rank-biserial; incerteza descritiva do speedup "
            "por bootstrap emparelhado de 95%.\n"
            "- Multiplicidade: correcção de Holm sobre as 54 comparações "
            "(2 implementações × 9 cenas/tamanhos × 3 configurações paralelas).\n"
            "- As repetições são temporais sobre uma única cena gerada por "
            "condição; não são réplicas independentes da distribuição de cenas.\n"
            "- O bootstrap e os testes descrevem diferenças condicionais às "
            "cenas fixas e não justificam generalização para populações de cenas.\n\n"
            "A interpretação dos valores-p do Wilcoxon pressupõe diferenças "
            "independentes e simétricas. As repetições são temporais e podem "
            "partilhar ruído ambiental; os valores-p devem, por isso, ser "
            "interpretados com cautela e não como prova de generalização.\n\n"
            "Os valores individuais estão em `paired_tests.csv`; medianas, "
            "quartis nearest-rank e dispersão estão em `descriptive_summary.csv`. "
            "Os SVG são gerados pelo mesmo script e não dependem de bibliotecas "
            "gráficas externas.\n\n"
            "Valores de fase iguais a zero representam fases não disponíveis "
            "para aquela implementação, não tempos medidos iguais a zero. "
            "`profiled_total_ms` e as fases provêm de uma execução instrumentada "
            "separada de `total_ms`.\n"
        )
        significant = [
            test for test in tests if float(test["holm_p"]) < 0.05
        ]
        destination.write(
            f"\nApós correcção de Holm, **{len(significant)} de {len(tests)}** "
            "comparações têm p-ajustado < 0,05. Esta contagem não substitui a "
            "leitura dos efeitos, intervalos e limitações acima.\n"
        )


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--input",
        type=Path,
        default=Path("data/broadphase_benchmark.csv"),
        help="benchmark CSV (default: %(default)s)",
    )
    parser.add_argument(
        "--output",
        type=Path,
        default=Path("data"),
        help="directory for generated summaries and SVG plots",
    )
    parser.add_argument(
        "--bootstrap-samples",
        type=int,
        default=20_000,
        help="paired bootstrap samples for percentile intervals (default: %(default)s)",
    )
    args = parser.parse_args()
    if args.bootstrap_samples < 1:
        parser.error("--bootstrap-samples must be positive")

    rows = load_rows(args.input)
    groups = group_rows(rows)
    args.output.mkdir(parents=True, exist_ok=True)
    write_descriptive_summary(args.output / "descriptive_summary.csv", groups)
    tests = make_paired_tests(groups, args.bootstrap_samples)
    write_tests(args.output / "paired_tests.csv", tests)
    write_scalability_plot(args.output / "scalability.svg", groups)
    write_boxplot(args.output / "boxplots_80000.svg", groups)
    write_readme_summary(args.output / "README.md", tests, len(rows))
    print(f"Analysed {len(rows)} rows; wrote outputs to {args.output}")


if __name__ == "__main__":
    main()
