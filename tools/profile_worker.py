"""Measure local JSON Lines round trips against one persistent packaged worker."""
import argparse
import json
import os
from pathlib import Path
from queue import Queue
import subprocess
import threading
from time import perf_counter


def measure(program):
    probes = [
        ("worker_start_and_ethanol", {"smiles": "CCO"}),
        ("warm_ethanol", {"smiles": "CCO"}),
        ("medium_20_carbon_graph", {"smiles": "C" * 20}),
        ("large_190_atom_graph", {"smiles": "C" * 190}),
        ("butane_20_candidates", {"smiles": "CCCC", "ensemble": {"count": 20}}),
        ("first_nuclide_lookup", {"physics": {"operation": "nuclide", "query": "C-14"}}),
        ("warm_nuclide_lookup", {"physics": {"operation": "nuclide", "query": "C-14"}}),
        ("whole_nuclide_chart", {"physics": {"operation": "nuclide_chart"}}),
    ]
    environment = {k: v for k, v in os.environ.items()
                   if not k.upper().startswith(("CHEMLAB_", "PYTHON", "QT_", "QML"))}
    environment["PATH"] = str(Path(os.environ["SystemRoot"]) / "System32")
    start = perf_counter()
    with subprocess.Popen([program], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          cwd=program.parent, env=environment) as process:
        replies = Queue()
        def read_lines():
            for line in process.stdout:
                replies.put(line)
            replies.put(b"")
        threading.Thread(target=read_lines, daemon=True).start()
        result = {}
        try:
            for name, request in probes:
                process.stdin.write(json.dumps(dict(request, id=name)).encode() + b"\n")
                process.stdin.flush()
                raw = replies.get(timeout=60)
                reply = json.loads(raw)
                if reply.get("id") != name or not reply.get("ok"):
                    raise ValueError(f"{name} failed: {reply.get('error')}")
                result[name] = {"ms": round((perf_counter()-start)*1000, 2), "response_bytes": len(raw)}
                start = perf_counter()
        finally:
            process.stdin.close()
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.kill()
        return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("worker", type=Path)
    args = parser.parse_args()
    print(json.dumps(measure(args.worker.resolve()), indent=2))
