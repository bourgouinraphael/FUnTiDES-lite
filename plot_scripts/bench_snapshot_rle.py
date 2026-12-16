#!/usr/bin/env python3
from snapshot_open import snapshot_to_dataframe
from timeit import default_timer as timer
import argparse
import subprocess
import os
import re
import numpy as np

parser = argparse.ArgumentParser(
        prog="Benchmark the snapshots",
        )

parser.add_argument("-s", "--sem_options", type=str, default="")
parser.add_argument("-f", "--snapshots_folder", type=str, default=".")
parser.add_argument("-ib", "--snapshots_interval", type=int, default=10)
parser.add_argument("-it", "--iterations", type=int, default=5)
parser.add_argument("-o", "--output_file", type=str, default="bench_snapshots_rle.csv")

args = parser.parse_args()

args_passed_to_sem = args.sem_options + f" --save-snapshot --snapshot-save-binary --snapshot-rle"

if not os.path.exists(args.snapshots_folder):
    os.mkdir(args.snapshots_folder)

def rmse(df1, df2):
    return np.sqrt(((df1["pressure"] - df2["pressure"])**2).sum())/df1["pressure"].abs().max()

def max_error(df1, df2):
    return ((df1["pressure"] - df2["pressure"]).abs().max())/df1["pressure"].abs().max()

def measure_snapshot_time(interval, additionnal_args, name):
    file = f"{args.snapshots_folder}/snapshot_rle_{interval}_{name}"

    result = subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --snapshot-path {file} --snapshot-interval {interval} {additionnal_args}", shell=True, capture_output=True)

    stdout = result.stdout.decode("utf-8")

    pattern_bytes_written = "Bytes written: ([0-9]*)"
    bytes_written = re.findall(pattern_bytes_written, stdout)
    if not bytes_written:
        print("Invalid output")
        exit(1)

    pattern_bytes_written_without_rle = "Bytes written without rle: ([0-9]*)"
    bytes_written_without_rle = re.findall(pattern_bytes_written_without_rle, stdout)
    if not bytes_written_without_rle:
        print("Invalid output")
        exit(1)

    result = [(i*interval, int(rle), int(no_rle)) for i, rle, no_rle in zip(range(len(bytes_written_without_rle)), bytes_written, bytes_written_without_rle)]

    os.remove(file)

    return result

configurations = {
        "binary": "--snapshot-rle-threshold 10",
        "quantized_16": "--snapshot-rle-threshold 10 --snapshot-quantisation-level 16",
        "quantized_8": "--snapshot-rle-threshold 10 --snapshot-quantisation-level 8",
        "binary_adaptative": "",
        "quantized_16_adaptative": "--snapshot-quantisation-level 16",
        "quantized_8_adaptative": "--snapshot-quantisation-level 8",
        }

with open(args.output_file, "w") as f:
    f.write("variant,iteration_num,bytes_written,bytes_written_without_rle\n")

    for name, config in configurations.items():

        result = measure_snapshot_time(args.snapshots_interval, config, name)
        for it, rle, no_rle in result:
            f.write(f"{name},{it},{rle},{no_rle}\n")
            f.flush()
        print(f"{name} done")

