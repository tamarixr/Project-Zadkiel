# Zadkiel

Experimental click timing mod for Geometry Dash 2.2091, Geode 6.1.0, Windows x64.

Zadkiel predicts early input corrections with native ghost physics and delivers delayed inputs. Prediction is experimental. Late correction and death rescue are not implemented.

## Build

Install the Geode CLI, SDK and Windows C++ build tools. Select SDK 6.1.0 and run `geode build`. Alpha.2 passed Windows CI. Alpha.3 compiled but failed at link time. Alpha.4 removes inline thread-local storage for the ghost journal and historical checkpoint deque; the new build is unverified.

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

One-step delay test defers eligible player 1 jump presses and releases by one command call. It only operates in classic single-player practice mode after three ordinary calls with index increments of two. Alpha.4 delivers pending input at the queued-input phase or before the first native player update if no queue call occurs. A missed boundary flushes pending input. Disable Scripted checkpoint test when testing delay. Use a short local level, test taps and holds, then die, pause and restart. The log records delay_request and delay_deliver. The delay is fixed, not a survivability prediction.

The binary audit is limited to 256 MiB and 60,000 command observations, with 64 active objects and 64 queued inputs per observation. It flushes periodically and on level exit. It compares an incomplete state subset. Native speculative simulation, adaptive correction and late correction are not implemented.

## Adaptive early correction

Enable Adaptive early correction (experimental), and disable One-step delay test and Scripted checkpoint test. Use a short local cube level with static blocks and spikes, in normal or practice mode. The predictor uses a detached player, native movement and collision checks, and tests offsets 0 through 3 with a 24-command survival horizon. The cooperative search budget is 2 ms. Unsupported geometry, missing guards, budget exhaustion and uncertain results use raw input. The original game is not rewound.

This path uses shared level collision data. The object activation journal and live-state audit do not prove full isolation. No native runtime test has been done on this version. Portals, triggers, slopes, dual mode, other gamemodes, time warp and half-step input are not supported. The predictor assumes the last held state remains held after the tested event. Late correction and death rescue are not implemented. Do not treat corrected runs as unassisted completions.

Ghost construction, state-copy and collision techniques are based on [Afterflow](https://github.com/afterflow-gd/afterflow), MIT, by prsevend. Its license is in third-party/afterflow-LICENSE.txt.

## Alpha.4

Early window, horizon and budget are configurable. Extended static gamemodes and basic yellow/pink/red orb and pad prediction are optional and unverified. Slopes, moving objects, portals, dual and arbitrary triggers are still unsupported. The game checks actual activation eligibility; touched activation flags are journaled and restored.

The historical replay audit captures up to nine native player checkpoints and actual jump events at ordinary command boundaries. It loads an earlier checkpoint into the ghost, first checks exact observed player-state equality during baseline replay, and then tests earlier input candidates. Candidate results are logged only. It never writes historical state into the live player or suppresses real deaths. Keep the audit off when playing outside a simple static cube test level. Native player checkpoint save and load have not yet been verified in this use.

The optional HUD displays prediction attempts, scheduled corrections and raw fallbacks. Scheduled corrections can be cancelled by a lifecycle change. Early correction remains opt-in. The native state comparison covers only the observed subset, not every mutable game object.

The alpha.4 release search tries the earlier press's delay first when possible, then falls back to raw input and smaller offsets. A release arriving while its press is still queued keeps that offset; this case is not separately simulated.

## Alpha.5

Alpha.4 passed Windows CI. Linked dual prediction, static slopes and portal boundaries are optional. Both linked players must survive the entire candidate; independent two-player controls and platformer remain unsupported. Portal boundaries reject a candidate that contacts a supported portal type, rather than predicting the transition. Moving, rotating and scaling effects are rejected. The static object allowlist remains restrictive and levels with arbitrary triggers may not be eligible.

Ghost trajectory audit samples one ordinary command every 16 command calls. The expected ghost player observation is compared to the real observation after the native command. Any input invalidates that sample. Require matching trajectory samples optionally gates adaptive prediction on eight consecutive matching samples. It is an exact subset comparison, not proof of full-state restoration or of every input path. The HUD includes match/mismatch counts. Historical replay remains single-player and audit-only; late correction and death rescue are not enabled.

Verbose timing trace is off by default to avoid logging every command during normal tests. Snapshot audit enables it automatically. Historical candidate search stops rather than moving an event across another recorded jump or repeating an already-held input.

## Alpha.6 native restoration

Enable Native restoration test (experimental) only on a disposable, small static cube practice level (up to 256 objects). Disable other physics mods and all correction/input tests for a same-state roundtrip. The transaction captures a native player checkpoint, held inputs, selected player fields, native world observations, object flags and counters. It loads the target through the native player checkpoint method, verifies the observed state, then rolls back and verifies the backup. It never writes historical command indexes or advances live physics. With adaptive early correction and Historical replay audit enabled, surviving earlier candidates can also be previewed and rolled back. No live late correction is committed. A failed rollback disables further prediction and restoration for the session; it is not a guarantee of full recovery. Exit the test level if that happens.

The log records restore_transaction. Result 1 is a verified preview rollback, 2 is a rejected target with verified rollback, and 3 is an unverified rollback. Result 0 is reserved for committed transactions in the standalone core and is not used by the native preview. Unsupported levels and setup failures do not count as completed tests. Native player checkpoint restoration cannot restore arbitrary trigger queues, moving objects, complete collision caches, audio or other unobserved state. No full-level restoration is claimed.

Alpha.5 failed native compilation because the trajectory header was missing the Geode namespace. Alpha.6 fixes that error and adds standalone transaction tests; Windows build and in-game restoration remain unverified.

The roundtrip is attempted at a sampled ordinary command boundary once per attempt after a completed test. World validation includes the inactive second player, collision-log counts, queue timestamps and object identity. These checks do not compare every native collision-log entry or all object caches. A failed backup capture or unverified rollback disables the session's predictor.

## Correction popups

A small `-N` appears near the player after an adaptive press is delivered on its scheduled ordinary command. N is the number of commands the raw press was early relative to the chosen timing. One is green, two yellow, three orange, and four or more red. The label scales up, rises and fades. Fixed-delay tests, releases, rejected predictions and flushed inputs do not show a popup. The popup reports delivered timing, not a confirmed avoided death. Only the latest eligible press in a rendered frame is shown. Disable Correction popups in Geode settings to hide it.

## Alpha.8

Afterflow's direct handleButton interception and real PlayerObject::update delivery clock replace the command-loop requirements for adaptive early correction. Fixed-delay diagnostics and historical replay retain the command clock. Adaptive correction uses the most recently observed ordinary player update delta. Mid-update inputs, nonstandard step rates and time warp bypass correction. Enable the prediction overlay to see intercepted inputs, probes, delivered corrected presses and the last bypass reason. The log records adaptive bypass, adaptive and adaptive_delivered messages.

Adaptive prediction no longer rejects the entire level based on unrelated distant objects or total object count. It filters native collision batches, aborts on contact with unsupported objects and rejects active move/rotate/scale effects. This is a local collision approximation, not simulation of arbitrary trigger timelines. Alpha.9 removes the practice-mode requirement for adaptive correction. The prediction still requires the full configured horizon and preserves the original held input assumption. The snapshot audit format is unchanged; the adaptive in-memory observation limit is increased to 2048 active objects. Historical and transaction tests still use their stricter bounds. No in-game validation of these changes has been performed.

## Alpha.9

Adaptive early correction is available in normal and practice mode. Fixed-delay, scripted checkpoint, historical replay and native restoration tests remain practice-only. Platformer, unsupported geometry, unsupported player states and nonstandard physics steps still bypass correction. Corrected runs are assisted runs. Alpha.8 passed Windows CI; alpha.9 has not been runtime-tested.

## Alpha.10 control panel

Open Zadkiel from the main menu or pause menu. Timing has five presets and three saved profile slots. Profiles include the enabled flag, early window, horizon, budget and five compatibility toggles. Loading a profile turns off fixed-delay, scripted input and the trajectory requirement; other diagnostic settings remain unchanged. The compatibility page edits the same Geode settings used by the predictor. Diagnostics shows session input/probe/delivery counts, the last bypass reason, mean and largest delivered correction, trajectory matches and the audit toggles. The panel saves changes through Geode. No preset is benchmarked against Afterflow. The Wide preset increases search cost and can exhaust the budget. The UI is not a new physics engine; late correction and death rescue remain unfinished.

## Alpha.11

The command-loop delta is measured in seconds, but PlayerObject::update and the native collision simulation use 60 Hz frame units. A normal 240 TPS native player delta is 0.25, not 1/240. This mismatch prevented alpha.10 from reaching prediction on ordinary player updates. Alpha.11 uses the correct native delta for adaptive prediction, trajectory audits and historical replay. It accepts a small tolerance around ordinary 240 TPS steps and still bypasses nonstandard steps and time warp. The overlay, diagnostics and log show the measured native delta. Missing simulation guards report their hook name when available. The command clock used by diagnostic tests is unchanged. The fix is based on Afterflow's TICK_DURATION and PlayerObject::update path; runtime verification remains pending.

## Alpha.12 panel redesign

The panel uses Seraphium's monochrome visual style as a reference: rounded surfaces, Segoe UI text, compact metric cards and switch controls. It still uses native Cocos/Geode nodes rather than Seraphium's Rust/OpenGL renderer. Drag the title bar to move it. The Appearance tab adjusts the scale, switches between dark and light, centers the window or resets the layout. Position, requested scale, theme and last tab are saved locally. The panel fits within the game viewport at opening and when moved or scaled. It remains modal and opens from the main and pause menus; no gameplay input is intentionally changed by the redesign. The standalone layout test checks bounds on small and large viewports. Native rendering and mouse interaction need in-game verification.

The header also acts as a master correction toggle. The text renderer tries Segoe UI, then Arial, then the original game bitmap font if native system-font creation fails. Layout fitting reserves space for the panel shadow.
