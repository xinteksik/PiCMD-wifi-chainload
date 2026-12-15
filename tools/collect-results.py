#!/usr/bin/env python3
"""Summarize an SD card's results directory without exposing credentials."""
import argparse
import csv
import json
from collections import Counter
from pathlib import Path


def collect(root):
    rows = []
    for folder in sorted(root.iterdir()):
        if not folder.is_dir():
            continue
        data = {}
        try:
            with (folder / "summary.json").open(encoding="utf-8") as source:
                data = json.load(source)
            if not isinstance(data, dict):
                raise ValueError("summary is not an object")
            if data.get("status") not in {"PASS", "FAIL", "SKIPPED", "UNSUPPORTED"}:
                raise ValueError("missing terminal status")
            status = data["status"]
            failure = data.get("failure", "")
        except (OSError, ValueError, TypeError):
            status = "INCOMPLETE"
            failure = "missing/invalid summary; inspect started.json and UART"
            try:
                data = json.loads((folder / "started.json").read_text(encoding="utf-8"))
                if not isinstance(data, dict):
                    data = {}
            except (OSError, ValueError):
                data = {}
        rows.append({
            "run": folder.name, "status": status,
            "model": data.get("model", ""), "serial": data.get("board_serial", ""),
            "build": data.get("build_id", ""), "ssid": data.get("ssid", ""),
            "country": data.get("country", ""), "utc": data.get("utc", ""),
            "local_time": data.get("local_time", ""), "ip": data.get("ip", ""),
            "rssi_dbm": data.get("rssi_dbm", ""), "channel": data.get("channel", ""),
            "elapsed_ms": data.get("elapsed_ms", ""), "failure": failure,
        })
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("results", type=Path, help="e.g. E:/results")
    parser.add_argument("--csv", type=Path, help="write an optional CSV overview")
    args = parser.parse_args()
    if not args.results.is_dir():
        parser.error("results directory does not exist")
    rows = collect(args.results)
    for row in rows:
        print(f"{row['run']}  {row['status']:11}  {row['model']:26}  {row['utc']}  {row['failure']}")
    counts = Counter(row["status"] for row in rows)
    print(f"Runs: {len(rows)}; " + ", ".join(f"{key}={value}" for key, value in sorted(counts.items())))
    if args.csv and rows:
        with args.csv.open("w", encoding="utf-8-sig", newline="") as output:
            writer = csv.DictWriter(output, fieldnames=list(rows[0]))
            writer.writeheader()
            # Avoid spreadsheet formula evaluation for SSIDs and other string fields.
            for row in rows:
                writer.writerow({key: "'" + value if isinstance(value, str) and value.startswith(("=", "+", "-", "@", "\t", "\r")) else value for key, value in row.items()})


if __name__ == "__main__":
    main()
