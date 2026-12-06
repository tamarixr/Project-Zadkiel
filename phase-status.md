# Phase status

## Phase 0

The physics trace hooks are declared in the 2.2091 bindings. The first in-game log confirmed execution of the trace hooks. The trace records command calls, not confirmed full physics ticks. The nominal 240 TPS rate and half-tick mapping still need runtime verification, including time warp.

| Hook | Status |
| --- | --- |
| GJBaseGameLayer::update(float) | Binding found, trace implemented |
| GJBaseGameLayer::processCommands(float, bool, bool) | Binding found, trace implemented |
| GJBaseGameLayer::getModifiedDelta(float) | Binding found, not hooked |
| GJBaseGameLayer::handleButton(bool, int, bool) | Binding found, trace implemented |
| GJBaseGameLayer::processQueuedButtons(float, bool) | Binding found, trace implemented |
| PlayerObject::pushButton(PlayerButton) | Binding found, not hooked |
| PlayerObject::releaseButton(PlayerButton) | Binding found, not hooked |
| PlayerObject::update(float) | Binding found, not hooked |
| PlayLayer::destroyPlayer(PlayerObject*, GameObject*) | Binding found, not hooked |

Sources: [bindings](https://github.com/geode-sdk/bindings/blob/main/bindings/2.2091/GeometryDash.bro), [Geode SDK](https://github.com/geode-sdk/geode/releases/tag/v6.1.0), [Click Between Frames](https://github.com/theyareonit/Click-Between-Frames).

Before closing Phase 0:

- Compile and install the Windows mod.
- Confirm both hooks register and the runtime self-check passes.
- Record command traces and confirm the actual full-step boundaries, including half-ticks and time warp. Compare against the executable if the trace is ambiguous.
- Test clean startup, level entry, pause, restart and exit. Confirm no change to gameplay.
- Test a missing required hook in a separate diagnostic build. Tracing must remain disabled and Geode or the mod must log the failure.

The Linux development environment has no Geode SDK or GD executable. The Windows workflow passed before the binary audit update. The trace parser tests are synthetic and do not verify any native hook.

## Phase 1

Removed at the owner's request. Speculative simulation must still be free of side effects.

## Phase 2

The trace samples the native queued button commands and logs dispatch time using a monotonic clock. The binding exposes the native timestamp, step, button, player and press flag. On Windows, `queueButton` is inline, so it is not hooked. Queue entries can repeat between samples. These are not verified hardware timestamps or full-tick mappings.

TODO: confirm clock domains, timestamp units, step boundaries, player mapping and input dispatch latency on the target executable. Test repeated scripted inputs and native input subdivision. Do not derive subtick fractions from the current trace until these checks pass.

## Phase 3

The standalone core steps an owned state value using a supplied function. It never calls the game. The test fixture is not a Geometry Dash physics simulator. A native single-step adapter and side-effect tests are missing.

TODO: identify the actual single-step boundary and audit calls to audio, particles, attempt tracking, completion, object mutation and save functions before enabling dry-run steps.

## Phase 4

The core keeps a bounded ring of owned per-tick snapshots and tests restoration against 10,001 reference fixture states. This tests the ring and fixture only. It does not prove game determinism.

TODO: implement complete native snapshots. Include both players, held inputs, gamemode, gravity, speed, object and group state, trigger queues, RNG, camera, time warp and pending events. Verify restoration on real levels over 10,000+ ticks before using it for gameplay.

## Later phases

The standalone search orders candidates by distance, preferring positive offsets on ties. Late offsets are disabled by default. It simulates from the earliest affected tick through the present and the lookahead horizon, accepts completion, shifts known paired releases, and returns the original timeline on budget abort. It requires the caller to supply an owned simulation state and the correct input timeline. A fixed diagnostic input scheduler exists. No native simulation adapter, independent release search, adaptive scheduler, rescue hook or overlay exists yet. The longest-survival fallback is experimental. The cooperative budget cannot interrupt an individual step.

No phase has passed all of its in-game acceptance criteria.

## Native audit update

The optional snapshot audit records owned scalar observations after native command processing, including both players, held buttons, RNG, camera, time warp, selected active object transforms and disable flags, and effect counts. It logs real game checkpoint creation and restoration without initiating either operation. Checkpoint payload counts and before/after attempt counts are recorded. The Python comparator checks two restored epochs for exact equality of the observed subset and matching dispatched inputs over 10,001 command observations. It does not assume command observations are full ticks.

The game adapter still lacks complete trigger/effect state, collision caches, inactive object state, actual full-step identification, transactional restoration and side-effect suppression. Native headless simulation is not enabled. The audit is opt-in and does not change inputs. A matching audit is insufficient to close steps 4–6. Windows compilation and in-game traces are required before expanding to native writes.

## Binary audit and input timing test

The first in-game log confirmed native hook execution, snapshot capture and checkpoint observation. Ordinary command calls used approximately 1/240 second and the command index normally advanced by two. The native current-step field was not a reliable clock. Hex log records were truncated. The test included other physics/input mods, so unmodified baseline determinism is not established.

The binary audit stores length-prefixed records and compares named fields. Attempt count and record seed are metadata; the live random seed remains part of the comparison. The script test injects a fixed press/release pair after native checkpoint restore. The one-step delay test defers actual practice-mode input dispatches after observing three ordinary command calls. The command boundary and injected phase remain runtime-unverified. Both tests are disabled by default; neither proves survival or provides automatic timing correction. Full state restoration, headless simulation, adaptive candidate selection and late rescue remain TODO.

## Ghost prediction

The alpha.2 Windows build passed. The alpha.3 experimental predictor uses a detached player with selected state copying, native update/rotation and live-layer collision queries. It is restricted to static classic cube practice levels; it rejects unsupported object types and simulation-side trigger calls. An activation journal and native observation comparison guard against some shared-state changes. These are not a complete rollback or proof of isolation. Missing guards disable prediction. The candidate search tests raw input first, then delays of 1–3 commands, and requires survival for the full horizon. It uses a cooperative 2 ms budget. Delayed releases for an already pending press preserve its offset; they are not independently validated while queued.

TODO: verify ghost trajectories against actual gameplay and audit additional mutable state, test side effects and runtime overhead, improve input phase alignment, extend supported object interactions and gamemodes, implement full snapshots and rewind for late correction, then verify death rescue. Native tests have not run for alpha.3.

## Alpha.4

Early window, horizon and budget are configurable. Extended static gamemodes and basic yellow/pink/red orb and pad prediction are optional and unverified. Slopes, moving objects, portals, dual and arbitrary triggers are still unsupported. The game checks actual activation eligibility; touched activation flags are journaled and restored.

The historical replay audit captures up to nine native player checkpoints and actual jump events at ordinary command boundaries. It loads an earlier checkpoint into the ghost, first checks exact observed player-state equality during baseline replay, and then tests earlier input candidates. Candidate results are logged only. It never writes historical state into the live player or suppresses real deaths. Keep the audit off when playing outside a simple static cube test level. Native player checkpoint save and load have not yet been verified in this use.

The optional HUD displays prediction attempts, scheduled corrections and raw fallbacks. Scheduled corrections can be cancelled by a lifecycle change. Early correction remains opt-in. The native state comparison covers only the observed subset, not every mutable game object.

Alpha.3 passed the Python and C++ tests and native compilation, but LLVM failed to link the inline thread-local ghost journal. Alpha.4 changes nontrivial ghost and historical storage to single-translation-unit game-thread storage. Pending inputs are delivered at the queued-input boundary, with a player-update fallback. A missed boundary cancels the experimental schedule. These changes have not been built or runtime-tested yet.

## Alpha.5

Alpha.4 passed Windows CI. Linked dual prediction, static slopes and portal boundaries are optional. Both linked players must survive the entire candidate; independent two-player controls and platformer remain unsupported. Portal boundaries reject a candidate that contacts a supported portal type, rather than predicting the transition. Moving, rotating and scaling effects are rejected. The static object allowlist remains restrictive and levels with arbitrary triggers may not be eligible.

Ghost trajectory audit samples one ordinary command every 16 command calls. The expected ghost player observation is compared to the real observation after the native command. Any input invalidates that sample. Require matching trajectory samples optionally gates adaptive prediction on eight consecutive matching samples. It is an exact subset comparison, not proof of full-state restoration or of every input path. The HUD includes match/mismatch counts. Historical replay remains single-player and audit-only; late correction and death rescue are not enabled.

The alpha.5 audit resets its match streak on unsupported sampled state, command-boundary failures, mode changes, and diagnostic mode changes. It does not certify future steps. The historical candidate search rejects overlapping recorded jump events. Verbose timing traces are disabled by default; the binary snapshot audit enables them automatically.

## Alpha.6 native restoration

Enable Native restoration test (experimental) only on a disposable, small static cube practice level (up to 256 objects). Disable other physics mods and all correction/input tests for a same-state roundtrip. The transaction captures a native player checkpoint, held inputs, selected player fields, native world observations, object flags and counters. It loads the target through the native player checkpoint method, verifies the observed state, then rolls back and verifies the backup. It never writes historical command indexes or advances live physics. With adaptive early correction and Historical replay audit enabled, surviving earlier candidates can also be previewed and rolled back. No live late correction is committed. A failed rollback disables further prediction and restoration for the session; it is not a guarantee of full recovery. Exit the test level if that happens.

The log records restore_transaction. Result 1 is a verified preview rollback, 2 is a rejected target with verified rollback, and 3 is an unverified rollback. Result 0 is reserved for committed transactions in the standalone core and is not used by the native preview. Unsupported levels and setup failures do not count as completed tests. Native player checkpoint restoration cannot restore arbitrary trigger queues, moving objects, complete collision caches, audio or other unobserved state. No full-level restoration is claimed.

Alpha.5 failed native compilation because the trajectory header was missing the Geode namespace. Alpha.6 fixes that error and adds standalone transaction tests; Windows build and in-game restoration remain unverified.

Backup capture is checked for observed mutations; a usable backup is rolled back even if capture validation fails. Scene identity, epoch, inactive player and collision-log counts are checked. Live player updates, queued-input processing and layer updates are blocked during speculative native calls. These guards do not prove that the engine has no other side effects.

## Alpha.8

Afterflow's direct handleButton interception and real PlayerObject::update delivery clock replace the command-loop requirements for adaptive early correction. Fixed-delay diagnostics and historical replay retain the command clock. Adaptive correction uses the most recently observed ordinary player update delta. Mid-update inputs, nonstandard step rates and time warp bypass correction. Enable the prediction overlay to see intercepted inputs, probes, delivered corrected presses and the last bypass reason. The log records adaptive bypass, adaptive and adaptive_delivered messages.

Adaptive prediction no longer rejects the entire level based on unrelated distant objects or total object count. It filters native collision batches, aborts on contact with unsupported objects and rejects active move/rotate/scale effects. This is a local collision approximation, not simulation of arbitrary trigger timelines; practice mode only. The prediction still requires the full configured horizon and preserves the original held input assumption. The snapshot audit format is unchanged; the adaptive in-memory observation limit is increased to 2048 active objects. Historical and transaction tests still use their stricter bounds. No in-game validation of these changes has been performed.

## Alpha.9

Adaptive early correction is available in normal and practice mode. Fixed-delay, scripted checkpoint, historical replay and native restoration tests remain practice-only. Platformer, unsupported geometry, unsupported player states and nonstandard physics steps still bypass correction. Corrected runs are assisted runs. Alpha.8 passed Windows CI; alpha.9 has not been runtime-tested.

## Alpha.10 control panel

Open Zadkiel from the main menu or pause menu. Timing has five presets and three saved profile slots. Profiles include the enabled flag, early window, horizon, budget and five compatibility toggles. Loading a profile turns off fixed-delay, scripted input and the trajectory requirement; other diagnostic settings remain unchanged. The compatibility page edits the same Geode settings used by the predictor. Diagnostics shows session input/probe/delivery counts, the last bypass reason, mean and largest delivered correction, trajectory matches and the audit toggles. The panel saves changes through Geode. No preset is benchmarked against Afterflow. The Wide preset increases search cost and can exhaust the budget. The UI is not a new physics engine; late correction and death rescue remain unfinished.

## Alpha.11

The command-loop delta is measured in seconds, but PlayerObject::update and the native collision simulation use 60 Hz frame units. A normal 240 TPS native player delta is 0.25, not 1/240. This mismatch prevented alpha.10 from reaching prediction on ordinary player updates. Alpha.11 uses the correct native delta for adaptive prediction, trajectory audits and historical replay. It accepts a small tolerance around ordinary 240 TPS steps and still bypasses nonstandard steps and time warp. The overlay, diagnostics and log show the measured native delta. Missing simulation guards report their hook name when available. The command clock used by diagnostic tests is unchanged. The fix is based on Afterflow's TICK_DURATION and PlayerObject::update path; runtime verification remains pending.

## Alpha.12 panel redesign

The panel uses Seraphium's monochrome visual style as a reference: rounded surfaces, Segoe UI text, compact metric cards and switch controls. It still uses native Cocos/Geode nodes rather than Seraphium's Rust/OpenGL renderer. Drag the title bar to move it. The Appearance tab adjusts the scale, switches between dark and light, centers the window or resets the layout. Position, requested scale, theme and last tab are saved locally. The panel fits within the game viewport at opening and when moved or scaled. It remains modal and opens from the main and pause menus; no gameplay input is intentionally changed by the redesign. The standalone layout test checks bounds on small and large viewports. Native rendering and mouse interaction need in-game verification.

The header also acts as a master correction toggle. The text renderer tries Segoe UI, then Arial, then the original game bitmap font if native system-font creation fails. Layout fitting reserves space for the panel shadow.
