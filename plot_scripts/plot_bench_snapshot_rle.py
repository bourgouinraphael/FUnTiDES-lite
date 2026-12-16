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

iterations = df["iteration_num"].unique()
plt.plot(iterations, [1]*len(iterations), color="black", linestyle="dashed")

for var in df["variant"].unique():
    data = df[df["variant"] == var]

    plt.plot(iterations, np.append((data["bytes_written_without_rle"]/data["bytes_written"]), np.full((len(iterations) - len(data["iteration_num"]),), 1)), label=var)

plt.legend()
plt.xlabel("Iteration")
plt.ylabel("Compression ratio")
plt.yscale("log")
plt.show()
