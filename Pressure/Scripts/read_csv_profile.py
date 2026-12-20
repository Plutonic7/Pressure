"""Summarise Unreal CSV profiles: median and slowest 1% per thread, then the largest costs.

python read_csv_profile.py                 the last measure_frame.py run
python read_csv_profile.py [--skip N] <file.csv> ...  any CSV profile; --skip drops the first N frames (loading)

A packaged build writes one by itself:
Pressure.exe -RenderOffscreen -ResX=1920 -ResY=1080 -ForceRes -windowed -nosound -unattended -csvGpuStats
  -csvCaptureFrames=6000 -ExitAfterCsvProfiling "-ExecCmds=r.VSync 0,t.MaxFPS 0,r.ScreenPercentage 100"
Plain Python, no editor needed.
"""
import csv
import glob
import json
import os
import statistics
import sys

csv.field_size_limit(1 << 30)  # events share one long field
TIMES = ("FrameTime", "GameThreadTime", "RenderThreadTime", "GPUTime")


def load(path, skip=0):
    with open(path, encoding="utf-8", errors="ignore", newline="") as source:
        rows = list(csv.reader(source))
    columns = {}
    for index, name in enumerate(rows[0]):
        values = []
        for row in rows[1 + skip:]:
            try:
                values.append(float(row[index]))
            except (IndexError, ValueError):
                pass  # the footer rows repeat the names and metadata
        if values:
            columns[name] = values
    return columns


def main():
    files = sys.argv[1:]
    skip = 0
    if files[:1] == ["--skip"]:
        skip, files = int(files[1]), files[2:]
    names = [os.path.basename(f) for f in files]
    if not files:
        folder = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Saved", "Profiling")
        with open(os.path.join(folder, "measure_frame.json")) as source:
            names = json.load(source)
        files = sorted(glob.glob(os.path.join(folder, "CSV", "*.csv")), key=os.path.getmtime)[-len(names):]
    profiles = [load(f, skip) for f in files]
    for name, columns in sorted(zip(names, profiles), key=lambda pair: names.index(pair[0])):
        frame = statistics.median(columns["FrameTime"])
        line = "%-16s %5.0f fps " % (name[:16], 1000.0 / frame)
        for key in TIMES:
            values = sorted(columns.get(key, [0.0]))
            line += " %s %6.2f ms (slowest 1%% %.1f)" % (key[:-4], statistics.median(values), values[int(len(values) * 0.99)])
        print(line)
    print("\nLargest costs in %s, median ms" % names[0])
    for prefix in ("GPU/", "Exclusive/GameThread/", "Exclusive/RenderThread/"):
        costs = sorted(((statistics.median(v), k) for k, v in profiles[0].items() if k.startswith(prefix)), reverse=True)
        for value, key in costs[:8]:
            print("  %6.2f  %s" % (value, key))


if __name__ == "__main__":
    main()
