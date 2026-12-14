import matplotlib.pyplot as plt
import pandas as pd

df = pd.read_csv("./histogram.csv")
non_zero = df[df["count"] > 0]
df = df.loc[non_zero.index.min():non_zero.index.max()]

counts = df["count"]
bins = df["from"]
width = df["to"] - df["from"]

plt.figure(figsize=(12, 6))

plt.bar(bins, counts, width=width, align="edge", edgecolor="black")

plt.yscale("log")
plt.xlabel("Value")
plt.ylabel("Count")
plt.title("Histogram")
plt.grid(axis="y", alpha=0.3)

plt.tight_layout()
plt.savefig("histogram.png", dpi=300)
plt.show()
