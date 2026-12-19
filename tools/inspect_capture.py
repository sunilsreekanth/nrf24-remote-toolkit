#!/usr/bin/env python3
"""Summarize a raw serial capture from firmware/raw_sniffer.

This is descriptive only. It counts packets and groups nearby arrivals into
bursts, showing the most common raw FIFO read in each burst. It does not
decode a remote-control protocol, and identical-looking FIFO reads are not
proof of a valid frame: CRC is disabled in the sniffer profile.

Standard library only. Usage:
    python tools/inspect_capture.py capture.log
    python tools/inspect_capture.py capture.log --gap-ms 250
"""

from __future__ import annotations

import argparse
import collections
import re
import sys
from dataclasses import dataclass
from pathlib import Path


PKT_RE = re.compile(r"^PKT\s+t=(\d+)\s+ch=(\d+)\s+p=(\d+)\s+([0-9A-Fa-f]{64})$")


@dataclass(frozen=True)
class Packet:
    t_ms: int
    channel: int
    pipe: int
    payload: str


def parse_log(lines):
    packets = []
    skipped = 0
    for raw in lines:
        line = raw.strip()
        if not line.startswith("PKT "):
            continue
        match = PKT_RE.match(line)
        if not match:
            skipped += 1
            continue
        t_ms, channel, pipe, payload = match.groups()
        packets.append(Packet(int(t_ms), int(channel), int(pipe), payload.upper()))
    return packets, skipped


def split_bursts(packets, gap_ms):
    bursts = []
    current = []
    previous = None
    for packet in packets:
        if previous is not None and packet.t_ms - previous.t_ms > gap_ms:
            bursts.append(current)
            current = []
        current.append(packet)
        previous = packet
    if current:
        bursts.append(current)
    return bursts


def summarize(path, gap_ms):
    packets, skipped = parse_log(path.open("r", encoding="utf-8", errors="replace"))

    print(f"Capture: {path}")
    if skipped:
        print(f"Malformed PKT lines skipped: {skipped}")
    if not packets:
        print("No valid PKT lines found.")
        return False

    span_ms = packets[-1].t_ms - packets[0].t_ms
    print(f"Packets: {len(packets)}  time: {packets[0].t_ms}..{packets[-1].t_ms} ms ({span_ms / 1000:.3f} s)")

    channels = collections.Counter(p.channel for p in packets)
    print("By channel: " + ", ".join(f"ch {ch}={n}" for ch, n in sorted(channels.items())))
    pipes = collections.Counter(p.pipe for p in packets)
    print("By pipe: " + ", ".join(f"p{pipe}={n}" for pipe, n in sorted(pipes.items())))

    bursts = split_bursts(packets, gap_ms)
    print(f"Bursts (gap > {gap_ms} ms): {len(bursts)}")
    for index, burst in enumerate(bursts, start=1):
        counts = collections.Counter(p.payload for p in burst)
        payload, occurrences = counts.most_common(1)[0]
        burst_channels = collections.Counter(p.channel for p in burst)
        channel_text = " ".join(f"{ch}:{n}" for ch, n in sorted(burst_channels.items()))
        start = burst[0].t_ms
        end = burst[-1].t_ms
        print(
            f"  Burst {index:03d}  t={start}..{end}  span={end - start} ms  "
            f"reads={len(burst)}  channels=[{channel_text}]  "
            f"most_common_raw={occurrences}x {payload}"
        )
    return True


def main(argv=None):
    parser = argparse.ArgumentParser(
        description="Summarize raw serial logs from the nRF24 remote-control sniffer starter."
    )
    parser.add_argument("capture", nargs="+", type=Path, help="serial capture text file(s) to inspect")
    parser.add_argument(
        "--gap-ms",
        type=int,
        default=400,
        help="split bursts when the gap between packet timestamps exceeds this (default: 400)",
    )
    args = parser.parse_args(argv)
    if args.gap_ms < 0:
        parser.error("--gap-ms must be zero or greater")

    any_packets = False
    for index, path in enumerate(args.capture):
        if index:
            print()
        try:
            if summarize(path, args.gap_ms):
                any_packets = True
        except OSError as exc:
            print(f"Could not read {path}: {exc}", file=sys.stderr)
    return 0 if any_packets else 1


if __name__ == "__main__":
    raise SystemExit(main())
