#!/usr/bin/env python3

import argparse
import subprocess
import os
import re
import tempfile
import shutil

parser = argparse.ArgumentParser(
    prog="Benchmark the PPM"
)

parser.add_argument("-s", "--sem_options", type=str, default="")
parser.add_argument("-it", "--iterations", type=int, default=1)
parser.add_argument("-o", "--output_file", type=str, default="bench_ppm.csv")

parser.add_argument(
    "--ppm-sizes",
    type=int,
    nargs="+",
    default=[128, 256, 512, 1024, 2048],
    help="Square PPM image sizes to benchmark"
)

parser.add_argument(
    "--snapshot-image-interval",
    type=int,
    nargs="+",
    default=[10, 100],
    help="Snapshot image intervals to benchmark"
)

parser.add_argument(
    "--ppm-plane",
    type=str,
    default="xy",
    choices=["xy", "xz", "yz"]
)

parser.add_argument("--ppm-position", type=float, default=-1)

parser.add_argument(
    "--ppm-palette",
    type=str,
    default="jet",
    choices=["jet", "viridis", "coolwarm"]
)

parser.add_argument(
    "--ppm-norm",
    type=str,
    default="local",
    choices=["local", "running"]
)

args = parser.parse_args()


# Validate benchmark arguments.
if args.iterations < 1:
    parser.error("--iterations must be at least 1")

if any(size <= 0 for size in args.ppm_sizes):
    parser.error("All PPM sizes must be positive")

if any(interval <= 0 for interval in args.snapshot_image_interval):
    parser.error("All snapshot intervals must be positive")


def measure_ppm_time(name, binary, size, interval, temp_folder, parallel):

    ppm_args = (
        f"--ppm-plane {args.ppm_plane} "
        f"--ppm-position {args.ppm_position} "
        f"--ppm-width {size} "
        f"--ppm-height {size} "
        f"--ppm-palette {args.ppm_palette} "
        f"--ppm-norm {args.ppm_norm} "
    )

    if binary:
        ppm_args += "--ppm-binary "

    parallel_arg = "--parallel" if parallel else ""

    command = (
        f"./build/bin/semproxy {args.sem_options} "
        f"{parallel_arg} "
        f"--save-snapshot-image "
        f"--snapshot-image-folder {temp_folder} "
        f"--snapshot-image-interval {interval} "
        f"{ppm_args}"
    )

    mode = "parallel" if parallel else "sequential"

    print(
        f"Measuring PPM time for {name} configuration, "
        f"size {size}, interval {interval}, mode {mode}"
    )

    result = subprocess.run(
        command,
        shell=True,
        capture_output=True
    )

    stdout = (
        result.stdout.decode("utf-8", errors="replace")
        + result.stderr.decode("utf-8", errors="replace")
    )

    if result.returncode != 0:
        print("semproxy failed:")
        print("Command:", command)
        print(stdout)
        raise RuntimeError("semproxy execution failed")

    # Extract PPM save time.
    pattern_ppm_time = r"PPM slice save time: ([0-9]*)ms"
    ppm_save_time = re.search(pattern_ppm_time, stdout)

    if not ppm_save_time:
        print("Invalid PPM timing output")
        print("Command:", command)
        print(stdout)
        raise RuntimeError("PPM timing not found")

    ppm_save_time = int(ppm_save_time.group(1))

    # Extract total execution time.
    pattern_total_time = r"Elapsed TotalExe Time : ([0-9.]*) seconds."
    total_time = re.search(pattern_total_time, stdout)

    if not total_time:
        print("Invalid total execution time output")
        print(stdout)
        raise RuntimeError("Total execution time not found")

    total_generation_time = float(total_time.group(1)) * 1000

    # Sum the sizes of all generated PPM files.
    filesize = sum(
        os.path.getsize(os.path.join(root, filename))
        for root, _, files in os.walk(temp_folder)
        for filename in files
    )

    # Remove generated files before the next benchmark.
    for entry in os.listdir(temp_folder):
        path = os.path.join(temp_folder, entry)

        if os.path.isdir(path):
            shutil.rmtree(path)
        else:
            os.remove(path)

    return (
        ppm_save_time,
        total_generation_time,
        filesize
    )


# PPM output configurations.
configurations = {
    "text": False,
    "binary": True,
}

# Always benchmark sequential and parallel execution.
parallel_modes = [False, True]


# Create a temporary folder for the entire benchmark.
temp_folder = tempfile.mkdtemp(prefix="ppm_benchmark_")

try:

    with open(args.output_file, "w") as f:

        f.write(
            "variant,size,interval,parallel,iteration,"
            "ppm_save_time,total_generation_time,filesize\n"
        )

        for size in args.ppm_sizes:

            print(f"\nStart size {size}x{size}")

            for interval in args.snapshot_image_interval:

                print(f"\nStart snapshot interval {interval}")

                for name, binary in configurations.items():

                    print(f"\nStart configuration {name}")

                    for parallel in parallel_modes:

                        mode = "parallel" if parallel else "sequential"

                        print(f"\nStart execution mode {mode}")

                        for iteration in range(args.iterations):

                            result = measure_ppm_time(
                                name,
                                binary,
                                size,
                                interval,
                                temp_folder,
                                parallel
                            )

                            f.write(
                                f"{name},{size},{interval},"
                                f"{parallel},{iteration},"
                                f"{result[0]},{result[1]},{result[2]}\n"
                            )

                            f.flush()

                            print(
                                f"{name}-{size}-{interval}-{mode}: "
                                f"iteration {iteration} done "
                                f"({result[0]}ms PPM save, "
                                f"{result[1]}ms total, "
                                f"{result[2]} bytes)"
                            )

finally:
    shutil.rmtree(temp_folder, ignore_errors=True)
    print(f"\nTemporary folder removed: {temp_folder}")


print(f"\nBenchmark finished. Results saved to {args.output_file}")