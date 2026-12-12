#!/usr/bin/env python3
from sismos_open import sismos_to_dataframe
import pandas as pd
import numpy as np
import argparse
import subprocess
import os

parser = argparse.ArgumentParser(
        prog="Sismos RLE evaluator",
        description="Small script to evaluate the compression gain and the error from RLE for sismos"
        )

parser.add_argument("-s", "--sem_options", type=str, default="")
parser.add_argument("-f", "--sismos_folder", type=str, default=".")
parser.add_argument("-i", "--sismos_interval", type=int, default=1)
parser.add_argument("-p", "--sismos_pos_file", type=str, default="./sismos_pos.csv")
parser.add_argument("--run", action=argparse.BooleanOptionalAction)

args = parser.parse_args()

precisions = [9, 8, 7, 6, 5, 4, 3, 2, 1]

if args.run:
    args_passed_to_sem = args.sem_options + f"--save-sismos --sismos-interval {args.sismos_interval} --sismos-pos-file {args.sismos_pos_file}"

    if not os.path.exists(args.sismos_folder):
        os.mkdir(args.sismos_folder)

    subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --sismos-save-file {args.sismos_folder}/sismos_binary --sismos-save-binary", shell=True)
    subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --sismos-save-file {args.sismos_folder}/sismos_binary_rle --sismos-save-binary --sismos-rle", shell=True)

    for precision in precisions:
        subprocess.run(f"./build/bin/semproxy {args_passed_to_sem} --sismos-save-file {args.sismos_folder}/sismos_binary_rle_{precision} --sismos-save-binary --sismos-rle --sismos-rle-min-distance 1e-{precision}", shell=True)

df_binary = sismos_to_dataframe(f"{args.sismos_folder}/sismos_binary", True)
df_binary = df_binary.sort_values(["iteration", "sismos_id"]).reset_index(drop=True)
df_binary_rle = sismos_to_dataframe(f"{args.sismos_folder}/sismos_binary_rle", True)
df_binary_rle = df_binary_rle.sort_values(["iteration", "sismos_id"]).reset_index(drop=True)
df_binary_precisions = []

for precision in precisions:
    df = sismos_to_dataframe(f"{args.sismos_folder}/sismos_binary_rle_{precision}", True)
    df = df.sort_values(["iteration", "sismos_id"]).reset_index(drop=True)
    df_binary_precisions.append(df)

size_binary= os.path.getsize(f"{args.sismos_folder}/sismos_binary")
size_binary_rle = os.path.getsize(f"{args.sismos_folder}/sismos_binary_rle")
size_binary_precisions = []
for precision in precisions:
    size_binary_precisions.append(os.path.getsize(f"{args.sismos_folder}/sismos_binary_rle_{precision}"))

def rmse(df1, df2):
    return np.sqrt(((df1["pressure"] - df2["pressure"])**2).sum())/df1["pressure"].abs().max()

def max_error(df1, df2):
    return ((df1["pressure"] - df2["pressure"]).abs().max())/df1["pressure"].abs().max()

print("RMSE:")
print(f"rle: {rmse(df_binary_rle, df_binary)}")
for index, precision in enumerate(precisions):
    print(f"rle round 1e-{precision}: {rmse(df_binary_precisions[index], df_binary)}")

print()
print("Max error:")
print(f"rle: {max_error(df_binary_rle, df_binary)}")
for index, precision in enumerate(precisions):
    print(f"rle round 1e-{precision}: {max_error(df_binary_precisions[index], df_binary)}")

print()
print("Compression:")
print(f"binary file size: {size_binary} bytes")
print(f"rle size: {round(size_binary_rle/size_binary*100, 2)}%")
for index, precision in enumerate(precisions):
    print(f"rle round 1e-{precision} size: {round(size_binary_precisions[index]/size_binary*100, 2)}%")
