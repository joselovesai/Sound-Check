import sys
import csv
import json
from pathlib import Path
import re
import statistics
import subprocess
import time

root = Path(__file__).resolve().parents[1]
build = root / "build"
tools = {
    "check_level": "Check whether the microphone volume is too quiet or too loud.",
    "check_balance": "Check left and right channels for stereo imbalance or one-sided audio.",
    "check_noise": "Measure background noise, buzzing or hum.",
    "check_clipping": "Detect clipping or distortion in recent speech."
}
names = dict(zip(tools, ["volume", "stereo", "noise", "clipping"]))
if "--baseline" in sys.argv:
    names = {name: name for name in tools}
canonical = {alias: name for name, alias in names.items()}
schemas = [{"type": "function", "function": {
    "name": names[name], "description": description,
    "parameters": {"type": "object", "properties": {}}
}} for name, description in tools.items()]
(build / "tools.json").write_text(json.dumps(schemas), encoding="utf8")


def words(text):
    return re.findall(r"[a-z0-9]+", text.lower())


def edits(reference, hypothesis):
    row = list(range(len(hypothesis) + 1))
    for i, word in enumerate(reference, 1):
        previous, row = row, [i]
        for j, candidate in enumerate(hypothesis, 1):
            row.append(min(previous[j]+1, row[-1]+1, previous[j-1]+(word != candidate)))
    return row[-1]


results = []
with (root / "tools/cases.csv").open() as cases:
    for case in csv.DictReader(cases):
        start = time.perf_counter()
        output = subprocess.check_output([
            str(build / "cactus.exe"), "--model", "whistle.cact", "--model", "needle3.cact",
            "--tools", "tools.json", "--audio", f"speech/{case['id']}.wav",
            "--audio-language", "en"], cwd=build, timeout=60)
        elapsed = round(1000 * (time.perf_counter() - start))
        reply = json.loads(output)
        if reply.get("error") or "audio_text" not in reply:
            raise RuntimeError(reply.get("error") or "Missing transcript")
        transcript = reply["audio_text"]
        calls = reply.get("function_calls", [])
        actual = ",".join(canonical.get(call["name"], call["name"]) for call in calls)
        correct = actual == case["expected"] and all(not c.get("arguments") for c in calls)
        results.append(dict(**case, transcript=transcript, proposed=actual, correct=correct,
                            errors=edits(words(case["text"]), words(transcript)),
                            elapsed_ms=elapsed, engine_peak_mb=reply.get("peak_ram_mb"),
                            confidence=reply.get("confidence")))
        print(case["id"], transcript, actual, elapsed, flush=True)
with (build / ("baseline.csv" if "--baseline" in sys.argv else "results.csv")).open("w", newline="") as report:
    writer = csv.DictWriter(report, fieldnames=results[0])
    writer.writeheader()
    writer.writerows(results)
print("Median ms", statistics.median(r["elapsed_ms"] for r in results))
print("Peak MB", max(r["engine_peak_mb"] or 0 for r in results))
print("Word edits / words", sum(r["errors"] for r in results),
      sum(len(words(r["text"])) for r in results))

