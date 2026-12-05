# Build 23452483: weapon owner and unpossessed character state

Inspected 2026-10-31 by read-only RPM, game PID 12984. EXE SHA-256:
B9CCB018C5685FD35B31CAA819CFC74E6264ED8CCE9B63C4179CDAA71120F38E.
Temporary detailed audit is outside the repository in work/fpv-feedback-20261031/session-audit.json.

Live reflected BP_Character_Base_C size 2400; CurPlayerState is ObjectProperty,
offset 2040, size 8. Several live BP_Character_MMC_C instances had Health=100,
DeathState=0, Pawn.PlayerState=null and CurPlayerState pointing to a live
BP_PlayerState_C with TeamID=1. This proves the old Pawn-only relation lookup
lost valid teams. It does not alone identify each remote player's current input.
Pilot presentation still needs the user's actual soldier/drone transition test.

Live reflected BP_Weapon_Base_C.OwnerAsPawn is offset 752; Actor.Owner is offset
344. Observed spawned BP_Weapon_AK-12_C actors with OwnerAsPawn=null while
Actor.Owner points to BP_Character_MMC_C. The previous agent rejected such a
weapon before selecting targets. New code checks Actor.Owner and object-table
index/serial before and after ApplySpread. It does not infer ownership from an
uninitialized Blueprint cache.

Live GA_WeaponFire_C.ApplySpread: NumParms=3, ParmsSize=56, native thunk
RVA 0x15d58a0, Script.Num=531. ExecuteUbergraph_GA_WeaponFire calls ApplySpread
by EX_LocalVirtualFunction (0x45) at script offsets 0xa1d and 0xbeb. This image's
GNatives table RVA 0xa0737e0 gives handler 0x15ddc40 for 0x45; its nonnative path
at 0x15ddcb5 passes the script interpreter 0x15d59a0. The existing interpreter
hook therefore covers these calls; the owner check was an independent blocker.
These observations do not establish accepted server damage.

Observed GA_WeaponFire_AK-12_C TraceMaxDistance=10000 cm (100 m) on this session's
instances. The UI's independent 500 m candidate limit does not increase weapon
reach. This is an observed weapon setting, not proof of every shot path or server
limit. Diagnostics retain weapon_trace_range_m for each redirected shot.

Profile incompatibility is rejected by exact EXE hash. All state links are read
fresh and validated against the live object table; absent teams remain unknown.
