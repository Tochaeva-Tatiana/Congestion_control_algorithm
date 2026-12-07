"""Draw one goodput graph from measurements and metadata written by the C++ stand."""
from pathlib import Path
import csv
import sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

# python3 plot_experiments.py data/WestwoodPlusCustom/<timestamp>
folder = Path(sys.argv[1]) if len(sys.argv) > 1 else Path.cwd()
with (folder / "experiment_metadata.csv").open(encoding="utf-8", newline="") as file:
    metadata = {row["parameter"]: row["value"] for row in csv.DictReader(file)}
with (folder / metadata["data_file"]).open(encoding="utf-8", newline="") as file:
    data = list(csv.DictReader(file))

time = [float(row["time_s"]) for row in data]
goodput = [float(row["goodput_bps"]) / 1e6 for row in data]

plt.figure(figsize=(12, 4))
plt.plot(time, goodput)
plt.xlabel("Time, s")
plt.ylabel("Goodput, Mbit/s")
plt.title(metadata["algorithm"] + " | duration=" + metadata["duration_s"] +
          " s | link=" + metadata["link_rate"] + " | noise=" + metadata["noise"])
plt.xlim(0, float(metadata["duration_s"]))
plt.ylim(bottom=0)
plt.grid(True)
plt.tight_layout()

project = Path(__file__).resolve().parent
output = project / "results" / metadata["algorithm"]
output.mkdir(parents=True, exist_ok=True)
image = output / (metadata["started_at"] + ".png")
plt.savefig(image, dpi=200)
plt.close()
print(image)
