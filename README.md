# Zadkiel

Experimental click timing mod for Geometry Dash 2.2091, Geode 6.1.0, Windows x64.

The game mod traces physics commands and input queues. It does not change inputs or prevent deaths yet. The separate timing core can search for corrected inputs using a test simulator. It has not been connected to the game.

## Build

Install the Geode CLI, SDK and Windows C++ build tools. Select SDK 6.1.0 and run `geode build`. The native build has not been tested.

## Tests

```
python -m unittest discover -s tests -v
cmake -S core -B core-build
cmake --build core-build --config Release
ctest --test-dir core-build -C Release --output-on-failure
```

Install the built mod and open a local test level with other gameplay mods disabled. Test at 60, 120 and 240 FPS, with input subdivision off and on. Repeat with time warp, pause, dual mode and restarts. Collect the Geode log and run `python tools/check_trace.py path/to/geode.log`.

The native step index is not yet a verified full physics tick. Queued timestamps and dispatch timestamps use different clocks until proven otherwise. Queue samples can repeat. The trace stops after 20,000 command calls (60,000 with snapshot audit enabled). Logging affects performance.

See `phase-status.md` for remaining checks.

## Native snapshot audit

Enable Snapshot audit in the Geode settings and restart the game. Use a small local practice level with manual checkpoints. Restore the same checkpoint twice and record the same inputs for at least 10,001 command observations per restore. Then run:

```
python tools/compare_native.py path/to/geode.log --epoch-a 1 --epoch-b 2
```

The comparator checks exact captured scalar bits and dispatched input order. It rejects missing observations, different checkpoint IDs, or captures exceeding the object/input limits. It does not certify full state or physics tick determinism. The audit never creates or restores checkpoints itself; normal game calls are observed. It does not run speculative physics. The audit retains the latest 32 command observations, with up to 64 active objects and 64 queued inputs per observation. Large levels can exceed these limits. Attempt counters are included to expose differences rather than normalize them. Logging affects timing; disable the audit for performance measurements.
