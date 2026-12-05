import argparse
from dataclasses import dataclass
from pathlib import Path
import re

PREFIX = "[Zadkiel] "
STATE = re.compile(r"audit_state epoch=(\d+) seq=(\d+) step=(-?\d+) command=(\d+) half=([01]) bounded=([01]) words=([0-9a-f]+)")
RESTORE = re.compile(r"audit_restore epoch=(\d+) id=(-?\d+) checkpoint_command=(-?\d+) attempts_before=(-?\d+) attempts_after=(-?\d+)")
DISPATCH = re.compile(r"dispatch=\d+ frame=\d+ cmd=(\d+) button=(-?\d+) down=([01]) p2=([01]) native_step=(-?\d+) observed_ns=-?\d+")


@dataclass(frozen=True)
class Sample:
    seq: int
    step: int
    command: int
    half: int
    bounded: bool
    words: tuple


def parse(text):
    epochs = {}
    restores = {}
    inputs = {}
    epoch = 0
    for line in text.splitlines():
        if PREFIX not in line:
            continue
        p = line.split(PREFIX, 1)[1].strip()
        if p.startswith("audit_restore "):
            m = RESTORE.fullmatch(p)
            if not m:
                raise ValueError("Malformed restore")
            e, ident, command, before, after = map(int, m.groups())
            if e != epoch + 1:
                raise ValueError("Unexpected restore sequence")
            epoch = e
            restores[e] = (ident, command, before, after)
        elif p.startswith("audit_state "):
            m = STATE.fullmatch(p)
            if not m:
                raise ValueError("Malformed snapshot")
            e, seq, step, command, half, bounded = map(int, m.groups()[:6])
            words = m.group(7)
            if e != epoch or len(words) % 16:
                raise ValueError("Invalid snapshot epoch or word encoding")
            samples = epochs.setdefault(e, [])
            if samples and seq != samples[-1].seq + 1:
                raise ValueError(f"Missing command sample in epoch {e}")
            samples.append(Sample(seq, step, command, half, bool(bounded),
                                  tuple(words[i:i+16] for i in range(0, len(words), 16))))
        elif p.startswith("dispatch="):
            m = DISPATCH.fullmatch(p)
            if not m:
                raise ValueError("Malformed dispatch")
            seq, button, down, player, step = map(int, m.groups())
            inputs.setdefault((epoch, seq), []).append((button, down, player, step))
        elif p.startswith("audit disabled:"):
            raise ValueError(p)
    return epochs, restores, inputs


def compare(text, a, b, count=10001):
    if a == b or a <= 0 or b <= 0 or count <= 0:
        raise ValueError("Choose distinct restored epochs and a positive sample count")
    epochs, restores, inputs = parse(text)
    if a not in restores or b not in restores or restores[a][:2] != restores[b][:2]:
        raise ValueError("Epochs must restore the same checkpoint ID and command")
    left, right = epochs.get(a, []), epochs.get(b, [])
    if min(len(left), len(right)) < count:
        raise ValueError(f"Need {count} observations in each epoch; got {len(left)} and {len(right)}")
    for i, (x, y) in enumerate(zip(left[:count], right[:count])):
        if not x.bounded or not y.bounded:
            raise ValueError(f"Capture exceeded its limit at observation {i}")
        if (x.step, x.command, x.half) != (y.step, y.command, y.half):
            raise ValueError(f"Step or command mismatch at observation {i}")
        if inputs.get((a, x.seq), []) != inputs.get((b, y.seq), []):
            raise ValueError(f"Dispatched inputs differ at observation {i}")
        if x.words != y.words:
            index = next((j for j, (u, v) in enumerate(zip(x.words, y.words)) if u != v),
                         min(len(x.words), len(y.words)))
            raise ValueError(f"State differs at observation {i}, step {x.step}, word {index}")
    return count


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("log", type=Path)
    p.add_argument("--epoch-a", type=int, required=True)
    p.add_argument("--epoch-b", type=int, required=True)
    args = p.parse_args()
    try:
        n = compare(args.log.read_text(encoding="utf-8", errors="replace"), args.epoch_a, args.epoch_b)
    except (OSError, ValueError) as exc:
        p.exit(1, f"{exc}\n")
    print(f"{n} matching command observations in the captured field subset.")
    print("Not a full physics-tick, complete state, or headless simulation verification.")
