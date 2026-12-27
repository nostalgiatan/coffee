"""Regenerate the README's measured JIT chart from the public timing table."""
import csv
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = HERE.parents[1] / "docs/reference/managed-timings.csv"
HOSTS = {
    "linux-x86_64": "Linux x64",
    "windows-x86_64": "Windows x64",
    "macos-aarch64": "macOS arm64",
    "macos-x86_64": "macOS x64",
}
with DATA.open(encoding="utf-8", newline="") as stream:
    rows = [r for r in csv.DictReader(stream)
            if r["suite"] == "exports-2048" and r["metric"] == "load_to_first"]
samples = {(r["platform"], r["round"]): r for r in rows}
revisions = {(r["baseline"][:7], r["candidate"][:7]) for r in rows}
if len(samples) != 8 or len(rows) != 8 or len(revisions) != 1 or any(r["n"] != "100" for r in rows):
    raise ValueError("Expected two complete rounds of 100 samples per platform")
base, head = revisions.pop()
svg = ['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 960 484" role="img">',
       '<title>Time from load to first result, P50 in milliseconds</title>',
       '<rect width="960" height="484" rx="16" fill="#211a19"/>',
       '<g font-family="system-ui, sans-serif" fill="#fff4de" font-size="16">']


def label(x, y, value, attrs=""):
    svg.append(f'<text x="{x}" y="{y}" {attrs}>{value}</text>')


label(28, 41, "Module load to first result", 'font-size="25" font-weight="700"')
label(28, 70, "2,048 exports   ·   100 samples per round   ·   P50 in ms   ·   Lower is faster", 'fill="#d9cbbd"')
label(28, 110, "Host")
label(184, 110, "Run")
label(764, 110, base, 'text-anchor="end" fill="#cec3b9"')
label(850, 110, head, 'text-anchor="end" fill="#ff995e"')
label(932, 110, "Change", 'text-anchor="end"')
scale = 400 / max(float(r[k]) for r in rows for k in ("a50", "b50"))
for i, (host, name) in enumerate(HOSTS.items()):
    top = 122 + i * 87
    svg.append(f'<path d="M28 {top}h904" stroke="#4b3e37"/>')
    label(28, top + 48, name, 'font-weight="600"')
    for rnd in [1, 2]:
        r = samples[host, str(rnd)]
        y = top + 22 + 40 * (rnd - 1)
        label(195, y + 6, rnd)
        for key, offset, x, color in [("a50", -9, 764, "#cec3b9"), ("b50", 2, 850, "#ff995e")]:
            ns = float(r[key])
            svg.append(f'<rect x="240" y="{y + offset}" width="{ns * scale:.2f}" height="8" rx="3" fill="{color}"/>')
            label(x, y + 6, f"{ns / 1e6:.3f}", f'text-anchor="end" fill="{color}"')
        label(932, y + 6, f'{float(r["delta50_pct"]):+.1f}%', 'text-anchor="end"')
svg.extend(["</g>", "</svg>"])
(HERE / "managed-jit.svg").write_text("\n".join(svg) + "\n", encoding="utf-8", newline="\n")
