import argparse
import math
import re
from collections import Counter
from pathlib import Path

NUMBER = r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?"
PREFIX = "[Zadkiel] "
FRAME = re.compile(rf"frame=(\d+) dt=({NUMBER})")
COMMAND = re.compile(
    rf"cmd=(\d+) frame=(\d+) dt=({NUMBER}) half=([01]) last=([01]) "
    rf"index=(-?\d+) step=(-?\d+) warp=({NUMBER})"
)

INPUT = re.compile(
    rf"(queued|dispatch)=(\d+) frame=(\d+) cmd=(\d+) button=(-?\d+) down=([01]) p2=([01]) "
    rf"native_step=(-?\d+) (timestamp|observed_ns)=({NUMBER})"
)


def finite(value):
    number = float(value)
    if not math.isfinite(number):
        raise ValueError("Non-finite trace value")
    return number


def analyze(text):
    frames = {}
    commands = []
    input_counts = Counter()
    last_dispatch_ns = None
    registered = checked = False
    for line in text.splitlines():
        if PREFIX not in line:
            continue
        payload = line.split(PREFIX, 1)[1].strip()
        if payload.startswith("disabled:"):
            raise ValueError(payload)
        if payload == "both trace hooks registered; runtime check pending":
            if registered:
                raise ValueError("Multiple registration records; use one game session")
            registered = True
        elif payload == "hook self-check passed; tracing only":
            if not registered or checked:
                raise ValueError("Unexpected self-check record")
            checked = True
        elif payload.startswith("frame="):
            match = FRAME.fullmatch(payload)
            if match is None or not checked:
                raise ValueError("Invalid frame record or missing self-check")
            index, dt = match.groups()
            index = int(index)
            if index != len(frames) + 1:
                raise ValueError("Non-consecutive frame trace")
            frames[index] = finite(dt)
        elif payload.startswith(("queued=", "dispatch=")):
            match = INPUT.fullmatch(payload)
            if match is None or not checked:
                raise ValueError("Invalid input record or missing self-check")
            kind, seq, frame, command, button, down, p2, step, clock, time = match.groups()
            if int(seq) != input_counts[kind] + 1 or int(frame) != len(frames) or int(command) != len(commands):
                raise ValueError("Unexpected input sequence or frame")
            if kind == "queued":
                if clock != "timestamp":
                    raise ValueError("Invalid queue clock")
                finite(time)
            else:
                if clock != "observed_ns" or not time.lstrip("-").isdigit():
                    raise ValueError("Invalid dispatch clock")
                ns = int(time)
                if last_dispatch_ns is not None and ns < last_dispatch_ns:
                    raise ValueError("Dispatch clock went backwards")
                last_dispatch_ns = ns
            input_counts[kind] += 1
        elif payload.startswith("cmd="):
            match = COMMAND.fullmatch(payload)
            if match is None or not checked:
                raise ValueError("Invalid command record or missing self-check")
            seq, frame, dt, half, last, index, step, warp = match.groups()
            seq, frame = int(seq), int(frame)
            if seq != len(commands) + 1:
                raise ValueError("Non-consecutive command trace")
            if frame != len(frames):
                raise ValueError("Command references an unexpected frame")
            commands.append((seq, frame, finite(dt), int(half), int(last),
                             int(index), int(step), finite(warp)))
    if not commands:
        raise ValueError("No command samples found")
    per_frame = Counter(row[1] for row in commands)
    distribution = Counter(per_frame.get(frame, 0) for frame in frames)
    deltas = Counter((a[3], b[5] - a[5]) for a, b in zip(commands, commands[1:])
                     if a[2] > 0 and b[5] >= a[5])
    return {
        "samples": len(commands),
        "queued_input_samples": input_counts["queued"],
        "dispatch_samples": input_counts["dispatch"],
        "logged_frames": len(frames),
        "frames_with_commands": len(set(per_frame) - {0}),
        "commands_before_first_frame": per_frame.get(0, 0),
        "calls_per_logged_frame": dict(sorted(distribution.items())),
        "half_flag_and_next_index_delta": dict(sorted(deltas.items())),
        "nonpositive_dt": sum(row[2] <= 0 for row in commands),
        "warp_values": sorted({row[7] for row in commands}),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        for key, value in analyze(args.log.read_text(encoding="utf-8", errors="replace")).items():
            print(f"{key}: {value}")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
    print("Trace structure only; physics tick semantics are not certified.")
