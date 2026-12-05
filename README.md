# Zadkiel

Experimental click timing mod for Geometry Dash 2.2091, Geode 6.1.0, Windows x64.

The game mod traces physics commands and input queues. It does not predict survival or prevent deaths. An optional one-step delay test changes jump timing in practice mode. The separate timing core can search for corrected inputs using a test simulator. It has not been connected to the game.

## Build

Install the Geode CLI, SDK and Windows C++ build tools. Select SDK 6.1.0 and run `geode build`. The previous Windows build passed CI.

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

## Native audit and delay test

Enable Snapshot audit in Geode settings, restart the game and use a local classic practice level. Disable other physics or input mods first. The log prints the full path of native-audit.bin. This file is replaced on the next audited launch. Send it with the Geode log.

```
python tools/compare_binary.py path/to/native-audit.bin
python tools/compare_binary.py path/to/native-audit.bin --epoch-a 1 --epoch-b 2 --require-script
```

Use the listed restore epochs for the same checkpoint. Omit --require-script for an unscripted comparison. Scripted checkpoint test injects one jump at command offsets 120 and 132 after each restore, once ordinary command progression has been observed. Do not click during the replay. Other inputs cancel the script. The audit keeps attempt count and record seed as metadata; the random seed is still compared.

One-step delay test defers eligible player 1 jump presses and releases by one command call. It only operates in classic single-player practice mode after three ordinary calls with index increments of two. It delivers at the next command entry, not at a proven identical native input phase. Disable Scripted checkpoint test when testing delay. Use a short local level, test taps and holds, then die, pause and restart. The log records delay_request and delay_deliver. The delay is fixed, not a survivability prediction.

The binary audit is limited to 256 MiB and 60,000 command observations, with 64 active objects and 64 queued inputs per observation. It flushes periodically and on level exit. It compares an incomplete state subset. Native speculative simulation, adaptive correction and late correction are not implemented.

## Adaptive early correction

Enable Adaptive early correction (experimental), and disable One-step delay test and Scripted checkpoint test. Use a short local cube level with static blocks and spikes, in practice mode. The predictor uses a detached player, native movement and collision checks, and tests offsets 0 through 3 with a 24-command survival horizon. The cooperative search budget is 2 ms. Unsupported geometry, missing guards, budget exhaustion and uncertain results use raw input. The original game is not rewound.

This path uses shared level collision data. The object activation journal and live-state audit do not prove full isolation. No native runtime test has been done on this version. Portals, triggers, slopes, dual mode, other gamemodes, time warp and half-step input are not supported. The predictor assumes the last held state remains held after the tested event. Late correction and death rescue are not implemented. Do not treat corrected runs as unassisted completions.

Ghost construction, state-copy and collision techniques are based on [Afterflow](https://github.com/afterflow-gd/afterflow), MIT, by prsevend. Its license is in third-party/afterflow-LICENSE.txt.
