# Autodrone interception and continuous control, 2026-11-21

Baseline: clean `9f219d3ebf16`. This is Aeris FPV (Windows C++ / UE game agent), not Project Echo/Godot. Godot and OpenGL checks are inapplicable; this project's full CTest includes Windows D3D11/DirectComposition and native Frida ABI checks.

## Implementation

- Cruise supports 5–100 m/s, with 100 for new configurations. Existing saved speeds are preserved (the current user had 40). Menu, configuration and agent have matching limits. 100 m/s is the tested software ceiling, not a measured engine/server maximum.
- Relative transverse-velocity feedback replaces chasing an extrapolated aimpoint. Correction increases as contact approaches. Force is reserved for lateral corrections even during full acceleration.
- Attack gain: 8/s. Corrective acceleration bound: 120 m/s². Total acceleration including measured gravity/damping compensation: 240 m/s². Navigation predicts the same controller. These are software limits, not real-drone parameters.
- A late dodge followed by a fly-by enables a distance-dependent capture speed for the next approach, rather than repeated cruise-speed passes. No hover timer is involved.
- Removed the attack-mode 150 ms brake latch and 120 ms local-planning gate. Clear paths resume next qualified Tick. Legacy hold mode retains its braking hysteresis; real obstacles and invalid data still stop unsafe movement.
- Exploration gets at most 22 of 30 queries per Tick and a 2 ms deadline. Mandatory fresh waypoint, momentum and predicted-path checks retain reserved calls and are not discarded when exploration times out. This bounds calls, not wall-clock duration of native engine queries.
- Live velocity agreeing with displacement bypasses filtering; kinematic differences use 25 ms instead of 100 ms smoothing. Ownership/body/discontinuity resets remain.
- Silent Aim was inspected and remains independent: hitscan redirection is not a physical interception controller. No offsets, packet/authority changes, collision disabling, teleportation or fabricated game contacts were added.

## Executed verification before clean packaging

Commands executed from the repository root, with final exit codes all 0:

```powershell
node tests/drone_tests.js
node tests/drone_navigation_tests.js
node tests/drone_agility_tests.js
python -m py_compile scripts/embed.py
node scripts/compare_drone_agility.js 9f219d3 work/agility-comparison.json
git diff --check
.\build.ps1
.\build\native\Release\AerisFPV.exe --probe 5 --pid 17864 --root 'C:\Users\levitant\Documents\Codex\2026-11-21\aeris-fpv-aeris-fpv-exe-c-2\work\game-probe'
```

MSVC v143 / SDK 10.0.26100.0 Release build succeeded. Full CTest: 17/17 passed, 27.76 s. Third-party FreeType warnings and optional missing PkgConfig did not fail the build. Final clean-package logs accompany the delivered binary.

The agent fixture passed 3,227 checks, including slow 4 ms native traces over ten successive Ticks and a 100 m/s request with measured 90 m/s velocity. Existing F9, identity, allies, death, context and force-scope checks remain. The embedded Frida engine passed 43,751 checks: 64 agility cases and 57 attack cases, including 48 obstacle runs (six geometries, four frame rates, two speeds), all without swept-body collisions. Legacy navigation and recovery passed too.

Existing attack tests were strengthened from endpoint proximity within 100 cm to swept contact within 30 cm, and extended to 20/30/60/120 Hz and 40/100 m/s. Integration invokes the production attack force controller explicitly. No old failing assertion was removed. A development failure in the original hold-mode chatter assertion was fixed by retaining its brake hysteresis. The new resume test asserts full forward acceleration, rather than an instantaneously achieved cruise velocity, after a fresh clear corridor.

## Numerical evidence

`compare_drone_agility.js` loads baseline math using `git show`. Identical trajectories, integration and 30 cm swept relative contact are used. At the same supported 40 m/s: baseline 24/32 contacts, current 32/32. Current 100 m/s separately passes 32/32. The JSON also includes baseline math with a hypothetical 100 m/s input, outside the old application's shipped limit; it is not a baseline gameplay result.

At 60 Hz, stationary 180 m: 5.33 s baseline at 40 m/s, 4.68 s current at 40, 2.22 s current at 100. Crossing 150 m: 4.85 / 4.13 / 1.95 s. Reversing target: 13.02 / 4.86 / 4.26 s. Close crossing at 10 m: baseline misses for 15 s; current reaches contact in 0.43 / 0.41 s. All 64 current open-space cases have zero zero-velocity commands. Necessary physical deceleration during turns remains.

## Runtime evidence and limits

Read-only probe: exit 0, `state=ready`, `gameplay=true`, build 23452483, 353 valid samples and one startup invalid sample. Two drones were identified. The controlled pawn was a soldier (`drone_control.ready=false`), on a remote client (`server_authority=false`). The probe applied no forces.

The desktop application remained the original running build. No GUI/computer/browser automation was used. New-drone flight, UE collision/tunnelling at 100 m/s, damage, replication and server acceptance remain unverified. Native/numerical results do not establish these effects or perfect interception of arbitrarily late reversals.

Close old Aeris FPV, start the delivered EXE, select 100 m/s (existing settings retain 40), possess a drone and start autopilot for the chosen target. F9 stop and menu/focus suspension remain. The deliverable report identifies the clean revision and binary hash.
