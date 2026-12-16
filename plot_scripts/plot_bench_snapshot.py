#!/usr/bin/env python3
import argparse
import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
import matplotlib as mpl
import matplotlib.colors as mcolors
import os

parser = argparse.ArgumentParser(
    prog="benchmark-snapshots",
)

parser.add_argument(
    "-i",
    "--input_file",
    type=str,
    default="bench_snapshots.csv",
    help="Path to the CSV file (default: bench_snapshots.csv)",
)

args = parser.parse_args()

if not os.path.exists("./plots"):
    os.mkdir("./plots")

df = pd.read_csv(args.input_file)
df["compute_time"] = df["total_generation_time"] - df["snapshot_save_time"]
df["total_time"] = df["total_generation_time"] + df["load_time"]

agg = (
    df.groupby(["interval", "variant"])
      .agg(
          load_mean=("load_time", "mean"),
          snapshot_save_mean=("snapshot_save_time", "mean"),
          compute_mean=("compute_time", "mean"),
          total_mean=("total_time", "mean"),
          total_std=("total_time", "std"),
          rmse_median = ("rmse", "median"),
          rmse_std = ("rmse", "std"),
          max_error_median = ("max_error", "median"),
          max_error_std = ("max_error", "std"),
          filesize_median = ("filesize", "median"),
          filesize_std = ("filesize", "std")
      )
      .reset_index()
)

agg = agg.sort_values(["interval", "variant"])

colors = {
        "binary": "blue",
        "quantized_16": "red",
        "quantized_8": "green",
        "default": "purple"
        }

def shade(colour: str, factor: float) -> str:
    """
    Return a lighter (factor>1) or darker (factor<1) shade of *colour*.
    factor is applied to the RGB components, clipped to [0,1] and converted back to hex.
    """
    rgb = mpl.colors.to_rgb(colour)                     # (r,g,b) ∈ [0,1]
    new_rgb = np.clip(np.array(rgb) * factor, 0, 1)
    return mpl.colors.to_hex(new_rgb)


def make_plot_time(dataset, name):

    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 8 / len(variants)

    fig, ax = plt.subplots(figsize=(12, 6))

    for i, variant in enumerate(variants):
        data = dataset[dataset["variant"] == variant]

        pos = (
            np.array(data["interval"])
            - (width * len(variants)) / 2
            + i * width
            + width / 2
        )

        ax.bar(pos, data["compute_mean"], width=width, color=shade(colors[variant], 0.4), label=f"compute {variant}")
        ax.bar(pos, data["snapshot_save_mean"], width=width, bottom=data["compute_mean"], color=shade(colors[variant], 0.8), label=f"snaphshot_save {variant}")
        ax.bar(pos, data["load_mean"], width=width, bottom=data["compute_mean"] + data["snapshot_save_mean"], color=shade(colors[variant], 1.2), label=f"load {variant}")

        ax.errorbar(pos, data["total_mean"], yerr=data["total_std"], fmt="none", ecolor="black", capsize=4)

    ax.set_xticks(np.array(intervals))
    ax.set_xticklabels(intervals, rotation=0)
    ax.set_xlabel("Snapshot interval")
    ax.set_ylabel("Time (ms)")

    plt.legend(loc = "upper left", fontsize = "small")
    plt.savefig(f"./plots/snapshot_{name}.pdf", format = "pdf")

def make_plot_compression(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 8 / len(variants)

    fig, ax = plt.subplots(figsize=(12, 6))

    for i, variant in enumerate(variants):
        data = dataset[dataset["variant"] == variant]

        pos = (
            np.array(data["interval"])
            - (width * len(variants)) / 2
            + i * width
            + width / 2
        )

        ax.bar(pos, data["filesize_median"], width=width, color=colors[variant], label=f"{variant}")

        ax.errorbar(pos, data["filesize_median"], yerr=data["filesize_std"], fmt="none", ecolor="black", capsize=4)

    ax.set_xticks(np.array(intervals))
    ax.set_xticklabels(intervals, rotation=0)
    ax.set_xlabel("Snapshot interval")
    ax.set_ylabel("Snapshot size (bytes)")

    plt.legend(loc = "upper left", fontsize = "small")
    plt.savefig(f"./plots/snapshot_{name}.pdf", format = "pdf")

def make_plot_rmse(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 8 / len(variants)

    fig, ax = plt.subplots(figsize=(12, 6))

    for i, variant in enumerate(variants):
        data = dataset[dataset["variant"] == variant]

        pos = (
            np.array(data["interval"])
            - (width * len(variants)) / 2
            + i * width
            + width / 2
        )

        ax.bar(pos, data["rmse_median"], width=width, color=colors[variant], label=f"{variant}")

        ax.errorbar(pos, data["rmse_median"], yerr=data["rmse_std"], fmt="none", ecolor="black", capsize=4)

    ax.set_xticks(np.array(intervals))
    ax.set_xticklabels(intervals, rotation=0)
    ax.set_xlabel("Snapshot interval")
    ax.set_ylabel("RMSE error")
    ax.set_yscale("log")

    plt.legend(loc = "upper left", fontsize = "small")
    plt.savefig(f"./plots/snapshot_{name}.pdf", format = "pdf")


def make_plot_max_error(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 8 / len(variants)

    fig, ax = plt.subplots(figsize=(12, 6))

    for i, variant in enumerate(variants):
        data = dataset[dataset["variant"] == variant]

        pos = (
            np.array(data["interval"])
            - (width * len(variants)) / 2
            + i * width
            + width / 2
        )

        ax.bar(pos, data["max_error_median"], width=width, color=colors[variant], label=f"{variant}")

        ax.errorbar(pos, data["max_error_median"], yerr=data["max_error_std"], fmt="none", ecolor="black", capsize=4)

    ax.set_xticks(np.array(intervals))
    ax.set_xticklabels(intervals, rotation=0)
    ax.set_xlabel("Snapshot interval")
    ax.set_ylabel("Max error")
    ax.set_yscale("log")

    plt.legend(loc = "upper left", fontsize = "small")
    plt.savefig(f"./plots/snapshot_{name}.pdf", format = "pdf")

make_plot_time(agg[agg["variant"] == "default"], "time_default")
make_plot_time(agg[(agg["variant"] == "default") | (agg["variant"] == "binary")], "time_default_binary")
make_plot_time(agg[(agg["variant"] == "quantized_8") | (agg["variant"] == "binary") | (agg["variant"] == "quantized_16")], "time_quantization")
make_plot_compression(agg[agg["variant"] == "default"], "size_default")
make_plot_compression(agg[(agg["variant"] == "default") | (agg["variant"] == "binary")], "size_default_binary")
make_plot_compression(agg[(agg["variant"] == "quantized_8") | (agg["variant"] == "binary") | (agg["variant"] == "quantized_16")], "size_quantization")
make_plot_rmse(agg[(agg["variant"] == "quantized_8") | (agg["variant"] == "quantized_16")], "rmse_quantization")
make_plot_max_error(agg[(agg["variant"] == "quantized_8") | (agg["variant"] == "quantized_16")], "max_error_quantization")
