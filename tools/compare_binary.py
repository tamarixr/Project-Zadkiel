import argparse
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path
import struct

MAGIC = b"ZDKAUD2\0"
MAX_WORDS = 2048
GLOBAL = ("step_command_index", "dual", "flipped", "time_warp", "queued_time_warp",
          "total_time", "level_time", "camera_x", "camera_y", "camera_zoom", "camera_angle",
          "area_effect_counter", "position_history_index", "move_effects", "rotate_effects",
          "scale_effects", "fade_effects", "tint_effects", "sfx_effects", "random_seed",
          "replay_random_seed", "platformer", "level_end")
PLAYER = ("x", "y", "rotation", "y_velocity", "platformer_x_velocity", "speed_multiplier",
          "gravity", "vehicle_size", "speed", "upside_down", "going_left", "ship", "bird",
          "ball", "dart", "robot", "spider", "swing", "dead", "on_ground", "touching_ground",
          "platformer", "dashing", "jump_buffered", "state_pre_jump", "holding_left",
          "holding_right", "collision_bottom", "collision_top", "collision_left",
          "collision_right", "total_time", "last_jump_time", "last_flip_time",
          "rotation_speed", "ground_y_velocity")
OBJECT = ("unique_id", "object_id", "x", "y", "rotation", "scale_x", "scale_y",
          "disabled", "invisible", "group_disabled", "group_disabled_temp", "enabled_groups")


@dataclass(frozen=True)
class Sample:
    seq: int
    step: int
    before: int
    after: int
    half: bool
    bounded: bool
    full: bool
    attempts: int
    record_seed: int
    words: tuple


def records(stream):
    if stream.read(8) != MAGIC:
        raise ValueError("Invalid binary audit header")
    while True:
        raw = stream.read(8)
        if not raw:
            break
        if len(raw) != 8:
            raise ValueError("Truncated record length")
        n, = struct.unpack("<Q", raw)
        if not 1 <= n <= MAX_WORDS:
            raise ValueError("Invalid record length")
        raw = stream.read(n * 8)
        if len(raw) != n * 8:
            raise ValueError("Truncated record payload")
        yield struct.unpack(f"<{n}Q", raw)


def parse(stream):
    epochs = defaultdict(list)
    restores = {}
    inputs = defaultdict(list)
    current = None
    for r in records(stream):
        kind = r[0]
        if kind == 5 and len(r) == 3:
            if current is not None and r[1] <= current:
                raise ValueError("Non-increasing epoch boundary")
            current = r[1]
        elif kind in (1, 2, 3, 4):
            if len(r) < 2:
                raise ValueError("Missing epoch")
            if current is None:
                current = r[1]
            if r[1] != current:
                raise ValueError("Unexpected epoch")
            if kind == 1 and len(r) > 11:
                _, epoch, seq, step, before, after, half, bounded, full, attempts, seed, *words = r
                if any(x not in (0, 1) for x in (half, bounded, full)):
                    raise ValueError("Invalid state flags")
                samples = epochs[epoch]
                if samples and seq != samples[-1].seq + 1:
                    raise ValueError(f"Missing observation in epoch {epoch}")
                samples.append(Sample(seq, step, before, after, bool(half), bool(bounded),
                                      bool(full), attempts, seed, tuple(words)))
            elif kind == 2 and len(r) == 6:
                if r[1] in restores:
                    raise ValueError("Duplicate restore")
                restores[r[1]] = tuple(r[2:])
            elif kind == 3 and len(r) == 10:
                if any(r[i] not in (0, 1) for i in (4, 5, 7, 8, 9)):
                    raise ValueError("Invalid input flags")
                inputs[(r[1], r[2])].append(tuple(r[3:6] + r[7:]))
            elif kind == 4 and len(r) == 9:
                pass
            else:
                raise ValueError("Invalid record shape")
        else:
            raise ValueError(f"Unknown record type {kind}")
    return epochs, restores, inputs


def named(words):
    i = 0
    fields = {}

    def add(name):
        nonlocal i
        if i >= len(words):
            raise ValueError("Incomplete state fields")
        fields[name] = words[i]
        i += 1
        return fields[name]

    def count(name):
        n = add(name)
        if n > 64:
            raise ValueError("Invalid bounded field count")
        return n

    for key in GLOBAL:
        add(key)
    for player in ("p1", "p2"):
        if not add(f"{player}.present"):
            continue
        for key in PLAYER:
            add(f"{player}.{key}")
        for j in range(count(f"{player}.held_count")):
            add(f"{player}.held[{j}].button")
            add(f"{player}.held[{j}].down")
    for j in range(count("queued_count")):
        for key in ("step", "button", "down", "p2"):
            add(f"queue[{j}].{key}")
    n = count("active_object_count")
    add("active_object_index")
    for j in range(n):
        prefix = f"object[{j}]"
        if add(f"{prefix}.present"):
            for key in OBJECT:
                add(f"{prefix}.{key}")
    if i != len(words):
        raise ValueError("Unexpected extra state fields")
    return fields


def compare(stream, a, b, count=10001, require_script=False):
    if a == b or a < 0 or b < 0 or count <= 0:
        raise ValueError("Choose distinct restored epochs and a positive sample count")
    epochs, restores, inputs = parse(stream)
    if a not in restores or b not in restores or restores[a][:2] != restores[b][:2]:
        raise ValueError("Epochs must restore the same checkpoint ID and command")
    left, right = epochs[a], epochs[b]
    if min(len(left), len(right)) < count:
        raise ValueError(f"Need {count} observations in each epoch; got {len(left)} and {len(right)}")
    if require_script:
        for epoch, samples in ((a, left), (b, right)):
            injected = [(i, event) for i, sample in enumerate(samples[:count])
                        for event in inputs[(epoch, sample.seq)] if event[3]]
            if (len(injected) != 2 or injected[0][1] != (1, 1, 0, 1, 1, 0) or
                    injected[1][1] != (1, 0, 0, 1, 1, 0) or
                    injected[1][0] - injected[0][0] != 12):
                raise ValueError(f"Epoch {epoch} did not record the expected scripted jump")
    for i, (x, y) in enumerate(zip(left[:count], right[:count])):
        if not x.bounded or not y.bounded:
            raise ValueError(f"Capture exceeded its limit at observation {i}")
        if not x.full or not y.full or x.half or y.half:
            raise ValueError(f"Unverified full-command boundary at observation {i}")
        if (x.before, x.after) != (y.before, y.after) or x.after != x.before + 2:
            raise ValueError(f"Command mismatch at observation {i}")
        if i and (x.before != left[i-1].after or y.before != right[i-1].after):
            raise ValueError(f"Discontinuous command index at observation {i}")
        if inputs[(a, x.seq)] != inputs[(b, y.seq)]:
            raise ValueError(f"Dispatched inputs differ at observation {i}")
        lx, ly = named(x.words), named(y.words)
        if lx != ly:
            key = next(k for k in dict.fromkeys((*lx, *ly)) if lx.get(k) != ly.get(k))
            raise ValueError(f"State differs at observation {i}, command {x.before}, field {key}: "
                             f"{lx.get(key)!r} != {ly.get(key)!r}")
    return count


if __name__ == "__main__":
    p = argparse.ArgumentParser()
    p.add_argument("audit", type=Path)
    p.add_argument("--epoch-a", type=int)
    p.add_argument("--epoch-b", type=int)
    p.add_argument("--count", type=int, default=10001)
    p.add_argument("--require-script", action="store_true")
    args = p.parse_args()
    try:
        with args.audit.open("rb") as stream:
            if args.epoch_a is None and args.epoch_b is None:
                epochs, restores, inputs = parse(stream)
                for epoch, samples in sorted(epochs.items()):
                    print(f"epoch {epoch}: {len(samples)} observations, "
                          f"{sum(x.full for x in samples)} ordinary full commands, "
                          f"{sum(not x.bounded for x in samples)} out of bounds, "
                          f"restore={restores.get(epoch)}")
            elif args.epoch_a is None or args.epoch_b is None:
                raise ValueError("Specify both epochs")
            else:
                print(f"{compare(stream, args.epoch_a, args.epoch_b, args.count, args.require_script)} matching observations")
                print("Captured subset only; not full native-state or headless simulation verification.")
    except (OSError, ValueError) as exc:
        p.exit(1, f"{exc}\n")
