# Aeris FPV

Use source, Git, executed tests and current runtime evidence as truth. Keep this independent of the original Aeris Arma repository. Do not change the original installation or settings.

Run `build.ps1` and all CTest checks for changes to gameplay paths. Record exact commands and observed exit codes. Unit/renderer/native ABI tests do not prove game effects. Game ESP and Silent Aim acceptance belongs to the user. Run movement experiments only in controlled environments; label network conditions separately.

Never add invented offsets, fake entities or unqualified stale data. Profiles must identify the exact EXE hash and evidence. Mutating functions start disarmed and are disarmed after context changes. Do not use GUI automation. Stop changes in any tree containing unrelated changes.

Per the user's later request, preserve Silent Aim user intent across death/respawn in the same session. Actual effects remain suspended until a new living controlled soldier is qualified. Process/world/controller/GameState changes disarm the intent. Fly/Speed and one-shot teleport requests remain disarmed/cancelled on control changes. Never replay an unacknowledged teleport automatically after an agent failure.

Per the user request on 2026-11-01, preserve Silent/penetration, Fly/Speed and survival toggle intent through death, possession and new matches within the same game process. Retire old agent generation and suspend actual effects until a fresh living owner and applicable authority are qualified. Startup, game process change/exit and agent error still disarm. One-shot teleport requests are still cancelled and never replayed. This supersedes the older context/possession intent reset rules above.
