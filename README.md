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

The native step index is not yet a verified full physics tick. Queued timestamps and dispatch timestamps use different clocks until proven otherwise. Queue samples can repeat. The trace stops after 20,000 command calls. Logging affects performance.

See `phase-status.md` for remaining checks.
