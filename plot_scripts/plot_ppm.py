#!/usr/bin/env python3

import argparse
from pathlib import Path

import pandas as pd
import matplotlib.pyplot as plt
import numpy as np


# ---------------------------------------------------------
# Arguments
# ---------------------------------------------------------

parser = argparse.ArgumentParser(
    description="Plot PPM benchmark results"
)

parser.add_argument(
    "-i", "--input",
    type=str,
    default="bench_ppm.csv",
    help="Benchmark CSV file"
)

parser.add_argument(
    "-o", "--output-dir",
    type=str,
    default="plots",
    help="Directory where plots will be saved"
)

parser.add_argument(
    "--no-show",
    action="store_true",
    help="Save plots without displaying them"
)

args = parser.parse_args()


# ---------------------------------------------------------
# Load and prepare data
# ---------------------------------------------------------

df = pd.read_csv(args.input)

required_columns = [
    "variant",
    "size",
    "interval",
    "parallel",
    "iteration",
    "ppm_save_time",
    "total_generation_time",
    "filesize"
]

missing = set(required_columns) - set(df.columns)

if missing:
    raise ValueError(f"Missing CSV columns: {missing}")

if df.empty:
    raise ValueError("The CSV file contains no benchmark results.")

# Convert parallel values to booleans.
df["parallel"] = (
    df["parallel"]
    .astype(str)
    .str.strip()
    .str.lower()
    .map({"true": True, "false": False})
)

if df["parallel"].isna().any():
    raise ValueError("Invalid values in the parallel column.")

output_dir = Path(args.output_dir)
output_dir.mkdir(parents=True, exist_ok=True)

sizes = sorted(df["size"].unique())
intervals = sorted(df["interval"].unique())

# Preserve a consistent format order.
preferred_variants = ["text", "binary"]

variants = [
    variant for variant in preferred_variants
    if variant in df["variant"].unique()
]

# Include any additional formats present in the CSV.
variants += [
    variant for variant in sorted(df["variant"].unique())
    if variant not in variants
]

# Color convention.
colors = {
    "text": "red",
    "binary": "blue",
}

# Fallback color for any additional format.
fallback_colors = plt.rcParams["axes.prop_cycle"].by_key()["color"]

for i, variant in enumerate(variants):
    if variant not in colors:
        colors[variant] = fallback_colors[i % len(fallback_colors)]


# Average measurements across iterations.
averages = (
    df.groupby(
        ["variant", "size", "interval", "parallel"],
        as_index=False
    )
    .agg({
        "ppm_save_time": "mean",
        "total_generation_time": "mean",
        "filesize": "mean"
    })
)


# ---------------------------------------------------------
# Plot configuration
# ---------------------------------------------------------

bar_width = 0.8 / (2 * len(variants))

# Center all bars around each image size.
offsets = {}

for i, variant in enumerate(variants):

    offsets[(variant, False)] = (
        -0.4 + (2 * i) * bar_width + bar_width / 2
    )

    offsets[(variant, True)] = (
        -0.4 + (2 * i + 1) * bar_width + bar_width / 2
    )


# ---------------------------------------------------------
# Generic timing plotting function
# ---------------------------------------------------------

def plot_time_metric(
    subset,
    interval,
    metric,
    ylabel,
    filename,
    title
):

    fig, ax = plt.subplots(figsize=(8, 5))

    x = np.arange(len(sizes))

    for variant in variants:

        for parallel in [False, True]:

            values = (
                subset[
                    (subset["variant"] == variant)
                    & (subset["parallel"] == parallel)
                ]
                .set_index("size")[metric]
                .reindex(sizes)
            )

            mode = "Parallel" if parallel else "Sequential"

            ax.bar(
                x + offsets[(variant, parallel)],
                values,
                bar_width,
                color=colors[variant],
                alpha=0.45 if parallel else 1.0,
                edgecolor="black",
                linewidth=0.5,
                label=f"{variant.capitalize()} - {mode}"
            )

    ax.set_title(f"{title} (interval = {interval})")
    ax.set_xlabel("Image size (pixels)")
    ax.set_ylabel(ylabel)

    ax.set_xticks(x)
    ax.set_xticklabels(sizes)

    ax.grid(axis="y", alpha=0.3)
    ax.legend()

    fig.tight_layout()

    fig.savefig(
        output_dir / filename,
        format="pdf",
        bbox_inches="tight"
    )

    return fig


# ---------------------------------------------------------
# Generate one set of plots per snapshot interval
# ---------------------------------------------------------

for interval in intervals:

    print(f"\nGenerating plots for interval {interval}")

    interval_data = averages[
        averages["interval"] == interval
    ]

    # -----------------------------------------------------
    # 1. PPM save time
    # -----------------------------------------------------

    fig1 = plot_time_metric(
        subset=interval_data,
        interval=interval,
        metric="ppm_save_time",
        ylabel="PPM save time (ms)",
        filename=f"ppm_save_time_interval_{interval}.pdf",
        title="PPM Save Time"
    )

    # -----------------------------------------------------
    # 2. Total generation time
    # -----------------------------------------------------

    fig2 = plot_time_metric(
        subset=interval_data,
        interval=interval,
        metric="total_generation_time",
        ylabel="Total generation time (ms)",
        filename=f"total_generation_time_interval_{interval}.pdf",
        title="Total Generation Time"
    )

    # -----------------------------------------------------
    # 3. File size
    # -----------------------------------------------------

    filesize_avg = (
        df[df["interval"] == interval]
        .groupby(
            ["variant", "size"],
            as_index=False
        )["filesize"]
        .mean()
    )

    fig3, ax3 = plt.subplots(figsize=(8, 5))

    x = np.arange(len(sizes))
    width = 0.8 / len(variants)

    for i, variant in enumerate(variants):

        values = (
            filesize_avg[
                filesize_avg["variant"] == variant
            ]
            .set_index("size")["filesize"]
            .reindex(sizes)
        )

        ax3.bar(
            x + (i - (len(variants) - 1) / 2) * width,
            values / (1024 * 1024),
            width,
            color=colors[variant],
            edgecolor="black",
            linewidth=0.5,
            label=variant.capitalize()
        )

    ax3.set_title(f"PPM File Size (interval = {interval})")
    ax3.set_xlabel("Image size (pixels)")
    ax3.set_ylabel("File size (MiB)")

    ax3.set_xticks(x)
    ax3.set_xticklabels(sizes)

    ax3.grid(axis="y", alpha=0.3)
    ax3.legend()

    fig3.tight_layout()

    fig3.savefig(
        output_dir / f"filesize_interval_{interval}.pdf",
        format="pdf",
        bbox_inches="tight"
    )


# ---------------------------------------------------------
# 4. Separate sequential baseline vs parallel speedup plots
# ---------------------------------------------------------

for variant in ["text", "binary"]:

    variant_data = interval_data[
        interval_data["variant"] == variant
    ]

    sequential = (
        variant_data[
            variant_data["parallel"] == False
        ]
        .set_index("size")["ppm_save_time"]
        .reindex(sizes)
    )

    parallel = (
        variant_data[
            variant_data["parallel"] == True
        ]
        .set_index("size")["ppm_save_time"]
        .reindex(sizes)
    )

    # Speedup = sequential time / parallel time.
    speedup = sequential / parallel.replace(0, np.nan)

    fig, ax = plt.subplots(figsize=(8, 5))

    color = colors[variant]

    # Sequential baseline.
    ax.axhline(
        y=1.0,
        color="black",
        linestyle="--",
        linewidth=1.5,
        label="Sequential baseline (1.0x)"
    )

    # Parallel speedup as a line.
    ax.plot(
        sizes,
        speedup,
        color=color,
        marker="o",
        markersize=8,
        linewidth=2,
        label="Parallel speedup"
    )

    ax.set_title(
        f"{variant.capitalize()} PPM - Parallel Speedup "
        f"(interval = {interval})",
        fontsize=13,
        fontweight="bold",
        pad=15
    )

    ax.set_xlabel("Image size (pixels)", fontsize=11)
    ax.set_ylabel("Speedup relative to sequential", fontsize=11)

    ax.set_xticks(sizes)

    ax.grid(
        axis="both",
        linestyle=":",
        alpha=0.5
    )

    ax.legend(
        loc="best",
        fontsize=9
    )

    fig.tight_layout()

    fig.savefig(
        output_dir /
        f"parallel_speedup_{variant}_interval_{interval}.pdf",
        format="pdf",
        bbox_inches="tight"
    )

    plt.close(fig)

# ---------------------------------------------------------
# Finish
# ---------------------------------------------------------

print("\nAll PDF plots saved in:", output_dir.resolve())

for interval in intervals:

    print(f"\nInterval {interval}:")

    print(f"  ppm_save_time_interval_{interval}.pdf")
    print(f"  total_generation_time_interval_{interval}.pdf")
    print(f"  filesize_interval_{interval}.pdf")
    print(f"  parallel_speedup_interval_{interval}.pdf")

print("\nBenchmark plotting finished.")
