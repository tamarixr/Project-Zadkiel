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
