#!/usr/bin/env python3
from sismos_open import sismos_to_dataframe
from timeit import default_timer as timer
import argparse
import subprocess
import os
import re
import numpy as np

parser = argparse.ArgumentParser(
        prog="Benchmark the sismos",
        )

parser.add_argument("-s", "--sem_options", type=str, default="")
parser.add_argument("-f", "--sismos_folder", type=str, default=".")
parser.add_argument("-ib", "--sismos_interval_start", type=int, default=1)
parser.add_argument("-ie", "--sismos_interval_end", type=int, default=10)
parser.add_argument("-is", "--sismos_interval_step", type=int, default=1)
parser.add_argument("-p", "--sismos_pos_file", type=str, default="./sismos_pos.csv")
parser.add_argument("-it", "--iterations", type=int, default=5)
parser.add_argument("-o", "--output_file", type=str, default="bench_sismos.csv")

args = parser.parse_args()

args_passed_to_sem = args.sem_options + f" --save-sismos --sismos-pos-file {args.sismos_pos_file}"

if not os.path.exists(args.sismos_folder):
    os.mkdir(args.sismos_folder)

def rmse(df1, df2):
    return np.sqrt(((df1["pressure"] - df2["pressure"])**2).sum())/df1["pressure"].abs().max()

def max_error(df1, df2):
    return ((df1["pressure"] - df2["pressure"]).abs().max())/df1["pressure"].abs().max()

def measure_sismos_time(interval, additionnal_args, name, binary, df_ref):
    file = f"{args.sismos_folder}/sismos_{interval}_{name}"

    if binary:
        additionnal_args += " --sismos-save-binary"

    result = subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --sismos-save-file {file} --sismos-save-interval {interval} {additionnal_args}", shell=True, capture_output=True)

    stdout = result.stdout.decode("utf-8")
    # print(stdout)

    pattern_sismos_save_time = "Sismos save time: ([0-9]*)ms"
    sismos_save_time = re.search(pattern_sismos_save_time, stdout)
    if not sismos_save_time:
        print("Invalid output")
        exit(1)

    sismos_save_time = int(sismos_save_time.group(1))

    pattern_total_time = "Elapsed TotalExe Time : ([0-9.]*) seconds."
    total_generation_time = re.search(pattern_total_time, stdout)
    if not total_generation_time:
        print("Invalid output")
        exit(1)

    total_generation_time = float(total_generation_time.group(1))*1000 # In milliseconds

    start = timer()
    df = sismos_to_dataframe(file, binary)
    end = timer()
    load_time = (end - start) * 1000

    filesize = os.path.getsize(file)

    current_rmse = rmse(df, df_ref)
    current_max_error = max_error(df, df_ref)

    os.remove(file)

    return (sismos_save_time, total_generation_time, load_time, filesize, current_rmse, current_max_error)

precisions = [9, 8, 7, 6, 5, 4, 3, 2]

configurations = {
        "binary": ["", True, 0],
        "rle": ["--sismos-rle", True, 0],
        "default": ["", False, 0],
     } | {
        f"rle_{x}" : [f"--sismos-rle --sismos-rle-min-distance 1e-{x}", True, 0] for x in precisions
     }

with open(args.output_file, "w") as f:
    f.write("variant,iteration,interval,sismos_save_time,total_generation_time,load_time,filesize,rmse,max_error\n")
    
    for interval in range(args.sismos_interval_end, args.sismos_interval_start - args.sismos_interval_step, -args.sismos_interval_step):
        print(f"Start interval {interval}")

        ref_file = f"{args.sismos_folder}/sismos_{interval}_ref"

        subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --sismos-save-file {ref_file} --sismos-save-interval {interval} --sismos-save-binary", shell=True)

        df_ref = sismos_to_dataframe(ref_file, True)

        os.remove(ref_file)

        for name, config in configurations.items():
            if config[2] > interval:
                print(f"{name} for interval {interval} was skipped")
    

            for iteration in range(args.iterations):
                result = measure_sismos_time(interval, config[0], name, config[1], df_ref)
                f.write(f"{name},{iteration},{interval},{result[0]},{result[1]},{result[2]},{result[3]},{result[4]},{result[5]}\n")
                f.flush()
                print(f"{name}-{interval}: iteration {iteration} done ({result[1]+result[2]}ms)")

