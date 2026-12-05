"""Read-only projection/session audit for the pinned FPV EXE. Never invokes game code."""
import argparse,hashlib,json,pathlib
from read_only_process import Reader
cli=argparse.ArgumentParser();cli.add_argument('--pid',type=int,required=True);args=cli.parse_args()
profile=json.loads((pathlib.Path(__file__).resolve().parents[1]/'profiles/23452483.json').read_text())
r=Reader(args.pid)
try:
 image=pathlib.Path(r.modules[0][1]);actual=hashlib.sha256(image.read_bytes()).hexdigest().upper()
 if actual!=profile['sha256'].upper():raise RuntimeError('EXE SHA-256 mismatch')
 off=lambda t,f:profile['types'][t]['fields'][f]['offset']
 world=r.val(r.base+profile['world_rvas'][0]);gi=r.val(world+off('World','OwningGameInstance'));player=r.val(r.val(gi+off('GameInstance','LocalPlayers')));pc=r.val(player+off('Player','PlayerController'));camera=r.val(pc+off('PlayerController','PlayerCameraManager'));pov=camera+off('PlayerCameraManager','CameraCachePrivate')+off('CameraCacheEntry','POV');gs=r.val(world+off('World','GameState'))
 legacy=r.val(r.base+profile['native']['legacy_y_fov_storage_ptr_rva'])
 result={'game_build':'23452483','exe_sha256':actual,'pid':args.pid,'local_player_axis_constraint':r.val(player+off('LocalPlayer','AspectRatioAxisConstraint'),'B'),'camera_fov':r.val(pov+off('MinimalViewInfo','FOV'),'f'),'camera_source_aspect':r.val(pov+off('MinimalViewInfo','AspectRatio'),'f'),'camera_axis_override_set':r.val(pov+off('MinimalViewInfo','bOverrideAspectRatioAxisConstraint'),'B'),'camera_axis_override':r.val(pov+off('MinimalViewInfo','AspectRatioAxisConstraint'),'B'),'constrain_aspect':bool(r.val(pov+off('MinimalViewInfo','bConstrainAspectRatio'),'B')&1),'legacy_y_fov':r.val(legacy,'B'),'get_projection_data_slot_target_rva':hex(r.val(r.val(player)+0x368)-r.base),'replicated_has_begun_play':r.val(gs+off('GameStateBase','bReplicatedHasBegunPlay'),'B')}
 print(json.dumps(result,indent=2))
finally:r.close()
