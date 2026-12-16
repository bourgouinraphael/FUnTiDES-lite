#!/usr/bin/env python3
import numpy as np
import pandas as pd
import argparse
import os
import matplotlib.pyplot as plt

parser = argparse.ArgumentParser(
    prog="benchmark-snapshots-rle",
)

parser.add_argument(
    "-i",
    "--input_file",
    type=str,
    default="bench_snapshots_rle.csv",
    help="Path to the CSV file (default: bench_snapshots_rle.csv)",
)

args = parser.parse_args()

if not os.path.exists("./plots"):
    os.mkdir("./plots")

df = pd.read_csv(args.input_file)

for var in df["variant"].unique():
    data = df[df["variant"] == var]

    plt.plot(data["iteration_num"], data["bytes_written"]/data["bytes_written_without_rle"], label=var)

plt.plot(data["iteration_num"], [1]*len(data["iteration_num"]), color="black", linestyle="dashed")

plt.legend()
plt.xlabel("Iteration")
plt.ylabel("Compression ratio")
plt.show()
