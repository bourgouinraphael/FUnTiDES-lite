#!/usr/bin/env python3
from snapshot_open import snapshot_to_dataframe
from timeit import default_timer as timer
import argparse
import subprocess
import os
import re


parser = argparse.ArgumentParser(
        prog="Benchmark the snapshots",
        )

parser.add_argument("-s", "--sem_options", type=str, default="")
parser.add_argument("-f", "--snapshots_folder", type=str, default=".")
parser.add_argument("-ib", "--snapshots_interval_start", type=int, default=10)
parser.add_argument("-ie", "--snapshots_interval_end", type=int, default=100)
parser.add_argument("-is", "--snapshots_interval_step", type=int, default=10)

args = parser.parse_args()

args_passed_to_sem = args.sem_options + f" --save-snapshot"

if not os.path.exists(args.snapshots_folder):
    os.mkdir(args.snapshots_folder)

def measure_snapshot_time(interval, additionnal_args, name, binary):
    file = f"{args.snapshots_folder}/snapshot_{interval}_{name}"

    if binary:
        additionnal_args += "--snapshots-save-binary"

    result = subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --snapshot-path {file} --snapshot-interval {interval} {additionnal_args}", shell=True, capture_output=True)

    stdout = result.stdout.decode("utf-8")

    pattern_snapshot_save_time = "Snapshot save time: ([0-9]*)ms"
    snapshot_save_time = re.search(pattern_snapshot_save_time, stdout)
    if not snapshot_save_time:
        print("Invalid output")
        exit(1)

    snapshot_save_time = int(snapshot_save_time.group(1))

    pattern_total_time = "Elapsed TotalExe Time : ([0-9.]*) seconds."
    total_time = re.search(pattern_total_time, stdout)
    if not total_time:
        print("Invalid output")
        exit(1)

    total_time = float(total_time.group(1))*1000 # In milliseconds

    start = timer()
    df = snapshot_to_dataframe(file, binary)
    end = timer()
    load_time = (end - start) * 1000

    return (snapshot_save_time, total_time, load_time)

print(measure_snapshot_time(100, "", "default", False))
