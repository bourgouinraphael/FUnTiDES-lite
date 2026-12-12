import struct
import pandas as pd
import numpy as np

def sismos_to_dataframe(file, is_binary):
    if not is_binary:
        return pd.read_csv(file)

    header_dtype = np.dtype([("coord_data_size", np.int8), ("pressure_data_size", np.int8), ("rle_enabled", np.int8), ("number_of_sismos", np.int32)])

    header = np.fromfile(file, dtype=header_dtype, count=1)
    number_of_sismos = header[0][3]

    offset = header_dtype.itemsize

    coords_dtype = np.dtype([("x", np.float32), ("y", np.float32), ("z", np.float32)])
    data_coords = np.fromfile(file, dtype=coords_dtype, offset=offset, count=number_of_sismos)
    df_coords = pd.DataFrame(data_coords, columns=data_coords.dtype.names)

    offset += coords_dtype.itemsize * number_of_sismos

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

if __name__ == "__main__":
    print(sismos_to_dataframe("../sismos.csv", True))
