#!/usr/bin/env python3
import argparse
import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
import matplotlib as mpl
import matplotlib.colors as mcolors
import os

parser = argparse.ArgumentParser(
    prog="benchmark-sismos",
)

parser.add_argument(
    "-i",
    "--input_file",
    type=str,
    default="bench_sismos.csv",
    help="Path to the CSV file (default: bench_sismos.csv)",
)

args = parser.parse_args()

if not os.path.exists("./plots"):
    os.mkdir("./plots")

df = pd.read_csv(args.input_file)
df["compute_time"] = df["total_generation_time"] - df["sismos_save_time"]
df["total_time"] = df["total_generation_time"] + df["load_time"]

agg = (
    df.groupby(["interval", "variant"])
      .agg(
          load_mean=("load_time", "mean"),
          sismos_save_mean=("sismos_save_time", "mean"),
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

cmap = mpl.colormaps["viridis"]
colors = {
        var: cmap(float(i) / (len(agg["variant"].unique()) - 1))
        for i, var in enumerate(agg["variant"].unique())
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

    width = 0.8 / len(variants)

    fig, ax = plt.subplots(figsize=(12, 6))

    for i, variant in enumerate(variants):
        data = dataset[dataset["variant"] == variant]

        pos = (
            np.array(data["interval"])
            - (width * len(variants)) / 2
            + i * width
            + width / 2
        )

        ax.bar(pos, data["compute_mean"], width=width, color=shade(colors[variant], 0.4))
        ax.bar(pos, data["sismos_save_mean"], width=width, bottom=data["compute_mean"], color=shade(colors[variant], 0.8), label=f"{variant}")
        ax.bar(pos, data["load_mean"], width=width, bottom=data["compute_mean"] + data["sismos_save_mean"], color=shade(colors[variant], 1.2))

        ax.errorbar(pos, data["total_mean"], yerr=data["total_std"], fmt="none", ecolor="black", capsize=4)

    ax.set_xticks(np.array(intervals))
    ax.set_xticklabels(intervals, rotation=0)
    ax.set_xlabel("Sismos interval")
    ax.set_ylabel("Time (ms)")

    plt.legend(loc = "upper right", fontsize = "small")
    plt.savefig(f"./plots/sismos_{name}.pdf", format = "pdf")

def make_plot_compression(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 0.8 / len(variants)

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
    ax.set_xlabel("Sismos interval")
    ax.set_ylabel("Sismos size (bytes)")

    plt.legend(loc = "upper right", fontsize = "small")
    plt.savefig(f"./plots/sismos_{name}.pdf", format = "pdf")

def make_plot_rmse(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 0.8 / len(variants)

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
    ax.set_xlabel("Sismos interval")
    ax.set_ylabel("RMSE error")
    # ax.set_yscale("log")

    plt.legend(loc = "upper right", fontsize = "small")
    plt.savefig(f"./plots/sismos_{name}.pdf", format = "pdf")


def make_plot_max_error(dataset, name):
    intervals = sorted(dataset["interval"].unique())
    variants  = sorted(dataset["variant"].unique())

    width = 0.8 / len(variants)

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
    ax.set_xlabel("Sismos interval")
    ax.set_ylabel("Max error")
    # ax.set_yscale("log")

    plt.legend(loc = "upper right", fontsize = "small")
    plt.savefig(f"./plots/sismos_{name}.pdf", format = "pdf")

make_plot_time(agg[agg["variant"] == "default"], "time_default")
make_plot_time(agg[(agg["variant"] == "default") | (agg["variant"] == "binary")], "time_default_binary")
make_plot_time(agg, "time_all")

make_plot_compression(agg[agg["variant"] == "default"], "size_default")
make_plot_compression(agg[(agg["variant"] == "default") | (agg["variant"] == "binary")], "size_default_binary")
make_plot_compression(agg, "size_all")

make_plot_rmse(agg[(agg["variant"] != "default") & (agg["variant"] != "binary")], "rmse")
make_plot_max_error(agg[(agg["variant"] != "default") & (agg["variant"] != "binary")], "max_error")
