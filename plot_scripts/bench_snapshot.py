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
parser.add_argument("-ib", "--snapshots_interval_start", type=int, default=10)
parser.add_argument("-ie", "--snapshots_interval_end", type=int, default=100)
parser.add_argument("-is", "--snapshots_interval_step", type=int, default=10)
parser.add_argument("-it", "--iterations", type=int, default=5)
parser.add_argument("-o", "--output_file", type=str, default="bench_snapshots.csv")

args = parser.parse_args()

args_passed_to_sem = args.sem_options + f" --save-snapshot"

if not os.path.exists(args.snapshots_folder):
    os.mkdir(args.snapshots_folder)

def rmse(df1, df2):
    return np.sqrt(((df1["pressure"] - df2["pressure"])**2).sum())/df1["pressure"].abs().max()

def max_error(df1, df2):
    return ((df1["pressure"] - df2["pressure"]).abs().max())/df1["pressure"].abs().max()

def measure_snapshot_time(interval, additionnal_args, name, binary, df_ref):
    file = f"{args.snapshots_folder}/snapshot_{interval}_{name}"

    if binary:
        additionnal_args += " --snapshot-save-binary"

    result = subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --snapshot-path {file} --snapshot-interval {interval} {additionnal_args}", shell=True, capture_output=True)

    stdout = result.stdout.decode("utf-8")

    pattern_snapshot_save_time = "Snapshot save time: ([0-9]*)ms"
    snapshot_save_time = re.search(pattern_snapshot_save_time, stdout)
    if not snapshot_save_time:
        print("Invalid output")
        exit(1)

    snapshot_save_time = int(snapshot_save_time.group(1))

    pattern_total_time = "Elapsed TotalExe Time : ([0-9.]*) seconds."
    total_generation_time = re.search(pattern_total_time, stdout)
    if not total_generation_time:
        print("Invalid output")
        exit(1)

    total_generation_time = float(total_generation_time.group(1))*1000 # In milliseconds

    start = timer()
    df = snapshot_to_dataframe(file, binary)
    end = timer()
    load_time = (end - start) * 1000

    filesize = os.path.getsize(file)

    current_rmse = rmse(df, df_ref)
    current_max_error = max_error(df, df_ref)

    os.remove(file)

    return (snapshot_save_time, total_generation_time, load_time, filesize, current_rmse, current_max_error)

configurations = {
        "binary": ["", True, 0],
        "quantized_16": ["--snapshot-quantisation-level 16", True, 0],
        "quantized_8": ["--snapshot-quantisation-level 8", True, 0],
        # "binary_rle": ["--snapshot-rle", True],
        # "quantized_16_rle": ["--snapshot-quantisation-level 16 --snapshot-rle", True],
        # "quantized_8_rle": ["--snapshot-quantisation-level 8 --snapshot-rle", True],
        "default": ["", False, 80],
        }

with open(args.output_file, "w") as f:
    f.write("variant,iteration,interval,snapshot_save_time,total_generation_time,load_time,filesize,rmse,max_error\n")

    for interval in range(args.snapshots_interval_end, args.snapshots_interval_start - args.snapshots_interval_step, -args.snapshots_interval_step):
        print(f"Start interval {interval}")

        ref_file = f"{args.snapshots_folder}/snapshot_{interval}_ref"
        
        subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --snapshot-path {ref_file} --snapshot-interval {interval} --snapshot-save-binary", shell=True, capture_output=True)

        df_ref = snapshot_to_dataframe(ref_file, True)

        os.remove(ref_file)

        for name, config in configurations.items():
            if config[2] > interval:
                print(f"{name} for interval {interval} was skipped")
                continue

            for iteration in range(args.iterations):
                result = measure_snapshot_time(interval, config[0], name, config[1], df_ref)
                f.write(f"{name},{iteration},{interval},{result[0]},{result[1]},{result[2]},{result[3]},{result[4]},{result[5]}\n")
                f.flush()
                print(f"{name}-{interval}: iteration {iteration} done ({result[1]+result[2]}ms)")


