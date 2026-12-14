import struct
import pandas as pd
import numpy as np

def snapshot_to_dataframe(file, is_binary):
    if not is_binary:
        return pd.read_csv(file)

    pressure_data_types = {
                0: np.float32,
                8: np.uint8,
                16: np.uint16
            }

    pressure_data_types_struct = {
                0: "f",
                8: "B",
                16: "H"
            }

    mm = np.memmap(file, dtype=np.uint8, mode='r')

    coordinate_data_size = int(mm[0])
    pressure_data_size = int(mm[1])
    quantisation_level = int(mm[2])
    rle_enabled = int(mm[3])
    number_of_nodes = struct.unpack("<i", mm[4:8])[0]

    offset = 8

    # dt_coords = np.dtype([("x", np.float32), ("y", np.float32), ("z", np.float32)])
    # data = np.fromfile(file, dtype=dt_coords, offset=offset, count=number_of_nodes)
    # print(data)
    data = np.array(list(struct.iter_unpack("<fff", mm[offset:number_of_nodes*4*3 + offset])))
    df_coords = pd.DataFrame(data, columns=["x", "y", "z"])

    offset_pressures = number_of_nodes*4*3 + offset

    if rle_enabled:
        pressure_letter = pressure_data_types_struct[quantisation_level]
        # rle_pressure_dtype = (pressure_dtype, np.int32)
        # dt_pressure_info = np.dtype([("pressure_min", np.float32), ("pressure_max", np.float32), ("iteration", np.int32)])
        current_offset = offset_pressures
        pmin = []
        pmax = []
        iterations = []
        raw = []
        while current_offset < len(mm):
            pmin.append(struct.unpack("<f", mm[current_offset:current_offset+4])[0])
            pmax.append(struct.unpack("<f", mm[current_offset+4:current_offset+8])[0])
            iterations.append(struct.unpack("<i", mm[current_offset+8:current_offset+12])[0])

            current_offset += 12
            current_num_nodes = 0
            raw.append([])
            while current_num_nodes < number_of_nodes:
                value, count = struct.unpack(f"<{pressure_letter}i", mm[current_offset:current_offset+4+pressure_data_size])
                raw[-1].extend([value]*count)
                current_offset += 4 + pressure_data_size
                current_num_nodes += count
        
        pmin = np.array(pmin)[:, None]
        pmax = np.array(pmax)[:, None]
        iterations = np.array(iterations)
        raw = np.array(raw)
    else:
        pressure_dtype = pressure_data_types[quantisation_level]

        dt_pressure = np.dtype([("pressure_min", np.float32), ("pressure_max", np.float32), ("iteration", np.int32), ("data", pressure_dtype, (number_of_nodes,))])
        data = np.fromfile(file, dtype=dt_pressure, offset=offset + number_of_nodes*4*3)

        raw = data["data"]
        pmin = data["pressure_min"][:, None]
        pmax = data["pressure_max"][:, None]
        iterations = data["iteration"]

    n_iter = len(iterations)

    if quantisation_level == 0:
        pressures = raw
    else:
        levels = 2 ** quantisation_level - 1 
        pressures = pmin + raw.astype(np.float32) / levels * (pmax - pmin)

    df = pd.DataFrame({
        "iteration": np.repeat(iterations, number_of_nodes),
        "node_id": np.tile(np.arange(number_of_nodes), n_iter),
        "x": np.tile(df_coords["x"].to_numpy(), n_iter),
        "y": np.tile(df_coords["y"].to_numpy(), n_iter),
        "z": np.tile(df_coords["z"].to_numpy(), n_iter),
        "pressure": pressures.ravel()
    })

    return df
