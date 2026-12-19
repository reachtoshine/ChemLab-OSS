"""Regenerate the compact PDG 2025 teaching subset with only the standard library."""
import hashlib
from pathlib import Path
import sys
from urllib.request import urlopen

URL = "https://pdg.lbl.gov/2025/mcdata/mass_width_2025.txt"
DIGEST = "24df41d7db48d8be875dbc8f69aab95fdf26a0512cd8c033cef2d73cc92c24ef"
IDS = {1, 2, 3, 4, 5, 6, 11, 12, 13, 14, 15, 16, 21, 22, 23, 24, 25,
       111, 211, 321, 311, 2212, 2112, 3122, 421}


def generate(raw):
    if hashlib.sha256(raw).hexdigest() != DIGEST:
        raise ValueError("PDG 2025 input checksum mismatch.")
    rows = {}
    for line in raw.decode("ascii").splitlines():
        if line.startswith("*") or not line.strip():
            continue
        ids = [int(line[i:i+8]) for i in range(0, 32, 8) if line[i:i+8].strip()]
        for pid in IDS.intersection(ids):
            if pid in rows:
                raise ValueError(f"Duplicate entry {pid}")
            rows[pid] = tuple(float(line[i:j]) if line[i:j].strip() else None for i, j in
                              ((33, 51), (52, 60), (61, 69), (70, 88), (89, 97), (98, 106)))
    # The neutral kaon flavor state mixes; data table labels it with K(S)/K(L) IDs.
    if set(rows) != IDS:
        raise ValueError(f"Missing entries: {IDS - rows.keys()}")
    return ('"""PDG 2025 subset. See docs/particle-data.md. Units are GeV in c=1 units."""\n'
            'MASS_WIDTH = {\n' + ''.join(f'    {k}: {v},\n' for k, v in sorted(rows.items())) + '}\n')


if __name__ == "__main__":
    raw = Path(sys.argv[1]).read_bytes() if len(sys.argv) > 1 else urlopen(URL, timeout=30).read(200000)
    Path(__file__).with_name("pdg2025.py").write_bytes(generate(raw).encode())
