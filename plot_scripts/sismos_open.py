import pandas as pd
import numpy as np

def sismos_to_dataframe(file, is_binary):
    if not is_binary:
        return pd.read_csv(file)

    header_dtype = np.dtype([("coord_data_size", np.int8), ("pressure_data_size", np.int8), ("rle_enabled", np.int8), ("number_of_sismos", np.int32)])

    header = np.fromfile(file, dtype=header_dtype, count=1)
    number_of_sismos = header[0][3]
    rle = header[0][2]

    offset = header_dtype.itemsize

    coords_dtype = np.dtype([("x", np.float32), ("y", np.float32), ("z", np.float32)])
    data_coords = np.fromfile(file, dtype=coords_dtype, offset=offset, count=number_of_sismos)
    df_coords = pd.DataFrame(data_coords, columns=data_coords.dtype.names)

    offset += coords_dtype.itemsize * number_of_sismos

    if not rle:
        pressure_dtype = np.dtype([("iteration", np.int32), ("data", np.float32, (number_of_sismos,))])
        data_pressures = np.fromfile(file, dtype=pressure_dtype, offset=offset)

        pressures = data_pressures["data"]
        iterations = data_pressures["iteration"]
        n_iter = len(iterations)

        df = pd.DataFrame({
            "iteration": np.repeat(iterations, number_of_sismos),
            "sismos_id": np.tile(np.arange(number_of_sismos), n_iter),
            "x": np.tile(df_coords["x"].to_numpy(), n_iter),
            "y": np.tile(df_coords["y"].to_numpy(), n_iter),
            "z": np.tile(df_coords["z"].to_numpy(), n_iter),
            "pressure": pressures.ravel()
        })

        return df
    
    record_dtype = np.dtype(
            [
                ("sismo_id", np.int32),
                ("iteration", np.int32),
                ("count", np.int32),
                ("pressure", np.float32),
            ]
        )
    records = np.fromfile(file, dtype=record_dtype, offset=offset)

# Compute start_iteration for every run
    start_iteration = records["iteration"] - (records["count"] - 1)

    # Build a 1‑D array that contains every iteration value of every
    # run.  The total number of rows is the sum of all `count` values.
    total_rows = int(np.sum(records["count"]))
    iterations_expanded = np.empty(total_rows, dtype=np.int32)
    sismo_id_expanded  = np.empty(total_rows, dtype=np.int32)
    pressure_expanded   = np.empty(total_rows, dtype=np.float32)

    offset = 0
    for i in range(len(records)):
        cnt = int(records["count"][i])
        # iterations for this run: start, start+1, …, iteration
        iterations_expanded[offset : offset + cnt] = start_iteration[i] + np.arange(cnt, dtype=np.int32)
        sismo_id_expanded[offset : offset + cnt]   = records["sismo_id"][i]
        pressure_expanded[offset : offset + cnt]    = records["pressure"][i]
        offset += cnt

    x_expanded = df_coords["x"].to_numpy()[records["sismo_id"]]
    y_expanded = df_coords["y"].to_numpy()[records["sismo_id"]]
    z_expanded = df_coords["z"].to_numpy()[records["sismo_id"]]
    x_expanded = np.repeat(x_expanded, records["count"])
    y_expanded = np.repeat(y_expanded, records["count"])
    z_expanded = np.repeat(z_expanded, records["count"])

    df = pd.DataFrame(
        {
            "iteration": iterations_expanded,
            "sismos_id": sismo_id_expanded,
            "x": x_expanded,
            "y": y_expanded,
            "z": z_expanded,
            "pressure": pressure_expanded,
        }
    )

    return df

if __name__ == "__main__":
    print(sismos_to_dataframe("../sismos.csv", True))
