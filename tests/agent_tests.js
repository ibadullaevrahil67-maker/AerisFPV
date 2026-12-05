'use strict';
// Executes the shipped agent code against an isolated memory/native-call model.
// This tests control flow, not the real game's ABI, physics or server authority.
const fs=require('fs'),vm=require('vm'),assert=require('assert');
const profile=JSON.parse(fs.readFileSync('profiles/23452483.json','utf8'));
const memory=new Map(),hooks=new Map(),keys=new Set(),messages=[];let replacement,receive,interval,input,checks=0;
class Pointer{
 constructor(n){this.n=Number(n);}add(n){return new Pointer(this.n+Number(n));}sub(n){return new Pointer(this.n-Number(n.n??n));}equals(p){return this.n===p.n;}compare(p){return Math.sign(this.n-p.n);}isNull(){return this.n===0;}toInt32(){return this.n|0;}toString(){return '0x'+this.n.toString(16);}readPointer(){return new Pointer(memory.get(this.n)||0);}readS32(){return memory.get(this.n)||0;}readU32(){return this.readS32();}readU8(){return this.readS32();}readU16(){return this.readS32();}readFloat(){return this.readS32();}readDouble(){return this.readS32();}writeU8(v){memory.set(this.n,v);}writeFloat(v){memory.set(this.n,v);}writeDouble(v){memory.set(this.n,v);}
}
const ptr=x=>new Pointer(Number(x?.n??x??0)),base=0x100000,local=0x200000,pc=0x210000,world=0x220000,move=0x230000,cm=0x240000,window=0x250000,ps=0x260000,hc=0x270000,hs=0x280000,vt=0x290000;
const off=(t,f)=>profile.types[t].fields[f].offset;
const set=(a,v)=>memory.set(a,v),field=(a,t,f,v)=>set(a+off(t,f),v);
const vector=(a,v)=>v.forEach((x,i)=>set(a+i*8,x));
const identity=(address,index,serial)=>{set(address+12,index);set(address+8,0);const a=base+profile.object_array_rva;set(a,0x300000);set(a+20,100);set(0x300000,0x310000);set(0x310000+index*24,address);set(0x310000+index*24+16,serial);return{address:ptr(address).toString(),index,serial};};
const id=identity(local,2,9);profile.world_rvas.forEach(rva=>set(base+rva,world));
field(pc,'Controller','Pawn',local);field(pc,'Controller','PlayerState',ps);field(local,'Pawn','Controller',pc);field(local,'Character','CharacterMovement',move);field(ps,'BP_PlayerState_C','TeamID',0);field(local,'FPVCharacter','HealthComponent',hc);field(local,'FPVCharacter','HealthSet',hs);field(hc,'FPVHealthComponent','DeathState',0);set(hs+off('FPVHealthSet','Health')+12,100);field(move,'CharacterMovementComponent','MovementMode',1);set(move,vt);set(local,vt);set(vt+profile.native.process_event_slot_bytes,base+0x5000);vector(pc+off('Controller','ControlRotation'),[0,0,0]);
const functions={'GA_WeaponFire_C.ApplySpread':'0x710000','BP_Character_Base_C.ReceiveTick':'0x720000','CharacterMovementComponent.SetMovementMode':'0x730000','Pawn.AddMovementInput':'0x740000','MovementComponent.StopMovementImmediately':'0x750000'};
const command={valid:true,age_ms:0,world:ptr(world).toString(),pc:ptr(pc).toString(),local:ptr(local).toString(),movement:ptr(move).toString(),camera_manager:ptr(cm).toString(),window:ptr(window).toString(),local_team:0,local_identity:id,generation:2,menu_open:false,targets:[],config:{fly:true,speed:false,silent:false,fly_speed:5,multiplier:2,aim_distance:500,fov:10,bone:'head',priority:'crosshair'}};
// Explicit authoritative host fixture. Ordinary client coverage below removes
// the role/GameMode independently; a valid local pawn alone is insufficient.
const gameMode=0x2a0000;command.authority_mode=identity(gameMode,80,88);
field(world,'World','AuthorityGameMode',gameMode);field(local,'Actor','Role',3);field(pc,'Actor','Role',3);
let componentQueries=0,componentHit=true,afterComponent=null,componentFlags=0,lastComponentHit=0,lastComponentLength=0,componentLocation=[1000,30,30];
let teleportCalls=0,placementAllowed=true;let allocation=0x900000;
let placementRule=null,afterPlacement=null;
function performTeleport(object,params){
 teleportCalls++;
 const destination=[params.readDouble(),params.add(8).readDouble(),params.add(16).readDouble()];
 const allowed=placementRule?placementRule(destination):placementAllowed;
 if(allowed)vector(memory.get(object.n+off('Actor','RootComponent'))+0x200,destination);
 params.add(profile.teleport.return_offset).writeU8(allowed?1:0);
 if(afterPlacement)afterPlacement(object,destination,allowed);
}
function setMode(object,mode){const cb=hooks.get(base+profile.native.set_movement_mode_rva),state={returnAddress:ptr(base+0x9999)};cb.onEnter.call(state,[object,ptr(mode),ptr(0)]);field(object.n,'CharacterMovementComponent','MovementMode',mode);cb.onLeave.call(state);}
function NativeFunction(address){if(address.n===1)return k=>keys.has(k)?0x8000:0;if(address.n===2)return()=>ptr(window);if(address.n===base+profile.native.get_max_speed_rva)return()=>600;if(address.n===base+0x5000)return(object,fn,params)=>{if(fn.toString()===functions['PrimitiveComponent.K2_LineTraceComponent']){componentQueries++;lastComponentLength=Math.hypot(...[0,8,16].map(i=>params.add(profile.obstacle_trace.component_end+i).readDouble()-params.add(profile.obstacle_trace.component_start+i).readDouble()));vector(params.n+profile.obstacle_trace.component_location,componentLocation);const h=params.n+profile.obstacle_trace.component_hit;lastComponentHit=h;set(h,73);set(h+173,componentFlags);vector(h+16,componentLocation);set(h+184,8);set(h+188,30);set(h+216,8);set(h+220,30);set(h+240,20302);params.add(profile.obstacle_trace.component_return).writeU8(componentHit?1:0);if(afterComponent)afterComponent();}else if(fn.toString()===functions['CharacterMovementComponent.SetMovementMode'])setMode(object,params.readU8());else if(fn.toString()===functions['Pawn.AddMovementInput'])input=[params.readDouble(),params.add(8).readDouble(),params.add(16).readDouble()];else if(fn.toString()===functions['MovementComponent.StopMovementImmediately'])input=[0,0,0];else if(fn.toString()===functions['Actor.K2_GetActorRotation'])vector(params.n,[10,20,30]);else if(fn.toString()===functions['Actor.K2_TeleportTo'])performTeleport(object,params);};throw new Error('unexpected native '+address);}
for(let i=0;i<profile.movement_responses.length;i++){const response=profile.movement_responses[i],address=0x780000+i*0x1000;functions[response.function]=ptr(address).toString();set(address+0xd8,base+response.exec_rva);}
functions['GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire']='0x7b0000';
functions['PrimitiveComponent.K2_LineTraceComponent']='0x7c0000';
functions['KismetSystemLibrary.LineTraceSingleForObjects']='0x7d0000';
functions['KismetSystemLibrary.SphereTraceSingleForObjects']='0x7d1000';
functions['BFL_Combat_C.ProcessCombatHit']='0x7e0000';
const combatPropertyFields=new Map();
profile.obstacle_trace.combat.parameter_fields.forEach(([offset,size],index)=>{
 const address=0x7e1000+index*0x100;combatPropertyFields.set(offset,address);
 set(address+0x44,offset);set(address+0x34,size);set(address+0x38,0x80);
 set(address+0x18,index+1<profile.obstacle_trace.combat.parameter_fields.length?address+0x100:0);
});set(0x7e0000+0x50,0x7e1000);
set(base+profile.obstacle_trace.callsite_rva,0xe8);
set(base+profile.obstacle_trace.callsite_rva+1,profile.obstacle_trace.native_trace_rva-profile.obstacle_trace.callsite_rva-5);
set(base+profile.obstacle_trace.muzzle_trace.callsite_rva,0xe8);
set(base+profile.obstacle_trace.muzzle_trace.callsite_rva+1,profile.obstacle_trace.muzzle_trace.native_trace_rva-profile.obstacle_trace.muzzle_trace.callsite_rva-5);
for(let i=0;i<profile.drone.component_bounds.code_hex.length/2;i++)set(base+profile.drone.component_bounds.code_rva+i,parseInt(profile.drone.component_bounds.code_hex.slice(i*2,i*2+2),16));
const rangeOwner=0x7f0000,rangeScript=0x7f1000,rangeProperty=0x7f2000;
identity(rangeOwner,90,190);set(rangeOwner+0x50,rangeProperty);set(rangeProperty+0x44,off('GA_WeaponFire_C','TraceMaxDistance'));set(rangeProperty+0x34,4);set(rangeProperty+0x18,0);
set(0x7b0000+32,rangeOwner);set(0x7b0000+0x60,rangeScript);set(0x7b0000+0x68,profile.shot_range.graph_bytes);set(0x7b0000+0xb0,profile.shot_range.graph_flags);
profile.shot_range.field_references.forEach(offset=>set(rangeScript+offset,rangeProperty));
const sandbox={options:{base:ptr(base).toString(),functions,command},profile,ptr,Process:{getCurrentThreadId:()=>1,getModuleByName:n=>n==='user32.dll'?{getExportByName:n=>ptr(n==='GetAsyncKeyState'?1:2)}:{base:ptr(base),size:0xb000000}},Memory:{copy:(to,from,n)=>{for(let i=0;i<n;i++)set(to.n+i,memory.get(from.n+i)||0);},alloc:n=>{allocation+=0x1000;return ptr(allocation);}},NativeFunction,NativeCallback:function(fn){return fn;},Interceptor:{replace:(a,fn)=>replacement=fn,attach:(a,cb)=>{hooks.set(a.n,cb);return{detach:()=>hooks.delete(a.n)};}},recv:(t,cb)=>receive=cb,send:p=>messages.push(p),setInterval:fn=>interval=fn,console};
vm.createContext(sandbox);vm.runInContext('const Echo={};\n'+fs.readFileSync('aeris/agent/03_math.js','utf8')+'\n'+fs.readFileSync('agent/drone_guidance.js','utf8')+'\n'+fs.readFileSync('agent/runtime.js','utf8'),sandbox);
const update=()=>receive({payload:command});
const script=(name,object=local)=>{const frame=ptr(0xa00000),result=ptr(0xa10000);set(frame.n+0x10,Number(functions[name]));const state={};const cb=hooks.get(base+profile.native.script_body_rva);cb.onEnter.call(state,[ptr(object),frame,result]);cb.onLeave.call(state);return result;};
const tick=()=>script('BP_Character_Base_C.ReceiveTick');
assert(!hooks.has(base+profile.obstacle_trace.native_trace_rva),'global trace hook must remain absent when obstacle mode is off');
function check(value,message){checks++;assert(value,message);}
keys.add(0x20);tick();check(input[2]===1&&input[0]===0,'Space must reach AddMovementInput after tick');check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===5,'physical movement mode requested');check(replacement(ptr(move))===500,'Fly speed m/s -> cm/s');
keys.add(0x57);keys.add(0x44);tick();check(Math.abs(Math.hypot(...input)-1)<1e-12,'3D input must not accelerate diagonally');
keys.clear();tick();check(input.every(x=>x===0),'no input stops owned flying movement');
command.config.speed=true;update();check(replacement(ptr(move))===500,'Fly takes priority; no double multiplier');
setMode(ptr(move),1);tick();interval();check(messages.some(x=>x.event==='fly_disabled'&&x.mode===1),'engine mode reset surfaced');check(messages.some(x=>x.event==='agent_status'&&x.flight_blocked),'blocked state visible');
command.config.fly=false;update();tick();command.config.fly=true;update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===5,'explicit off/on rearms');
command.config.fly=false;update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===3,'owned Fly restores to falling');setMode(ptr(move),1);check(replacement(ptr(move))===1200,'Speed uses current native baseline');check(replacement(ptr(0xdead))===600,'foreign movement never affected');
command.menu_open=true;update();check(replacement(ptr(move))===600,'open menu blocks mutation');command.menu_open=false;command.config.speed=false;command.config.fly=true;update();tick();field(pc,'Controller','Pawn',0xdead);tick();check(messages.some(x=>x.event==='fly_restore_abandoned'),'possession change abandons stale restoration');check(replacement(ptr(move))===600,'possession change blocks speed');field(pc,'Controller','Pawn',local);
// Real target revalidation path, with synthetic pointers explicitly isolated.
command.config.fly=false;command.config.speed=true;setMode(ptr(move),1);
field(local,'Actor','Role',2);update();check(replacement(ptr(move))===600,'autonomous client cannot change authoritative speed by changing only prediction');
command.config.fly=true;update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===1,'client-only Fly cannot create a temporary visual mode');
field(local,'Actor','Role',3);field(pc,'Actor','Role',2);update();tick();check(replacement(ptr(move))===600,'controller authority must also agree');
field(pc,'Actor','Role',3);field(world,'World','AuthorityGameMode',0);update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===1,'authority role without an authoritative world is insufficient');
field(world,'World','AuthorityGameMode',gameMode);identity(gameMode,80,99);update();tick();check(replacement(ptr(move))===600,'reused authoritative GameMode address cannot authorize movement');
identity(gameMode,80,88);update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===5,'qualified authoritative host still uses real movement APIs');
command.config.fly=false;command.config.speed=false;update();tick();setMode(ptr(move),1);
command.config.fly=false;command.config.silent=true;const enemy=0x400000,mesh=0x410000,asset=0x420000,ehc=0x430000,ehs=0x440000,eps=0x450000,bones=0x460000,weapon=0x470000,ability=0x480000;const target=identity(enemy,3,10);Object.assign(target,{team:1,mesh:ptr(mesh).toString(),asset:ptr(asset).toString(),pose_frame:10,pose_age_ms:0,head:0,chest:1,bone_count:2});command.targets=[target];field(enemy,'Pawn','PlayerState',eps);field(eps,'BP_PlayerState_C','TeamID',1);field(enemy,'FPVCharacter','HealthComponent',ehc);field(enemy,'FPVCharacter','HealthSet',ehs);field(ehc,'FPVHealthComponent','DeathState',0);set(ehs+off('FPVHealthSet','Health')+12,100);set(ehs+off('FPVHealthSet','MaxHealth')+12,100);field(enemy,'Character','Mesh',mesh);field(mesh,'SkinnedMeshComponent','SkinnedAsset',asset);field(mesh,'SkeletalMeshComponent','LastPoseTickFrame',10);set(mesh+0x638,0);set(mesh+0x5f0,bones);set(mesh+0x5f8,2);vector(bones+32,[1000,30,30]);vector(bones+96+32,[1000,30,0]);vector(mesh+0x1e0+32,[0,0,0]);vector(mesh+0x1e0+64,[1,1,1]);set(mesh+0x1e0+24,1);set(ability+0x5a0,weapon);identity(weapon,4,11);identity(eps,5,12);field(weapon,'Actor','Owner',local);set(weapon+0x2f0,0);vector(ability+0x6c8,[0,0,0]);set(ability+0x490,50000);vector(cm+off('PlayerCameraManager','CameraCachePrivate')+off('CameraCacheEntry','POV')+off('MinimalViewInfo','Rotation'),[0,0,0]);update();const result=script('GA_WeaponFire_C.ApplySpread',ability);check(result.readDouble()>0&&result.add(8).readDouble()>0,'actual ApplySpread return changes');check(messages.some(x=>x.event==='shot_direction_redirected'&&x.target_index===3),'actual shot-path diagnostics');const original=messages.filter(x=>x.event==='shot_direction_redirected').length;command.config.aim_distance=1;update();script('GA_WeaponFire_C.ApplySpread',ability);check(messages.filter(x=>x.event==='shot_direction_redirected').length===original,'distance revalidated before shot');command.config.aim_distance=500;command.config.fov=1;update();script('GA_WeaponFire_C.ApplySpread',ability);check(messages.filter(x=>x.event==='shot_direction_redirected').length===original,'angular FOV revalidated');
// Exact live AK-12 ownership case: Actor.Owner is set and OwnerAsPawn is null.
command.config.fov=10;command.config.aim_distance=500;update();
const countRedirects=()=>messages.filter(x=>x.event==='shot_direction_redirected').length;
let count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count+1,'AK-12 with null OwnerAsPawn uses actual Actor.Owner');
field(weapon,'Actor','Owner',0xdead);set(weapon+0x2f0,local);count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count,'stale OwnerAsPawn cannot authorize a foreign shot');field(weapon,'Actor','Owner',local);set(weapon+0x2f0,0);
field(enemy,'Pawn','PlayerState',0);field(enemy,'BP_Character_Base_C','CurPlayerState',eps);target.team_source='BP_Character_Base_C.CurPlayerState';target.player_state=ptr(eps).toString();update();count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count+1,'unpossessed pilot uses real qualified Blueprint player state');
field(enemy,'BP_Character_Base_C','CurPlayerState',0);count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count,'missing pilot team is never assumed enemy');
field(enemy,'Pawn','PlayerState',eps);update();const frame=ptr(0xa00000),callState={},shotHook=hooks.get(base+profile.native.script_body_rva);set(frame.n+0x10,Number(functions['GA_WeaponFire_C.ApplySpread']));shotHook.onEnter.call(callState,[ptr(ability),frame,ptr(0xa10000)]);identity(weapon,4,99);count=countRedirects();shotHook.onLeave.call(callState);check(countRedirects()===count,'weapon address reuse during shot aborts mutation');
// Executes the shipped one-shot teleport path on an isolated native/memory model.
functions['Actor.K2_TeleportTo']='0x760000';functions['Actor.K2_GetActorRotation']='0x770000';
const localRoot=0xb00000,targetRoot=0xb01000,localCapsule=0xb02000,targetCapsule=0xb03000,gs=0xb04000,point=0xb05000,pointRoot=0xb06000,pointList=0xb07000;
field(local,'Actor','RootComponent',localRoot);field(enemy,'Actor','RootComponent',targetRoot);vector(localRoot+0x200,[0,0,90]);vector(targetRoot+0x200,[1000,0,90]);field(local,'Character','CapsuleComponent',localCapsule);field(enemy,'Character','CapsuleComponent',targetCapsule);
for(const capsule of [localCapsule,targetCapsule]){field(capsule,'CapsuleComponent','CapsuleHalfHeight',90);field(capsule,'CapsuleComponent','CapsuleRadius',34);vector(capsule+0x220,[1,1,1]);}
command.config.fly=false;command.config.silent=false;command.teleport={id:1,age_ms:0,kind:'player',target:{address:ptr(enemy).toString(),index:3,serial:10,team:1},label:'player'};update();tick();
check(teleportCalls===1&&memory.get(localRoot+0x200)===882,'player teleport places own physical capsule next to live target');check(memory.get(localRoot+0x210)===100,'capsule feet/height used for landing');tick();check(teleportCalls===1,'same request never applies twice');
command.teleport={...command.teleport,id:2};placementAllowed=false;update();tick();check(messages.some(x=>x.event==='teleport_result'&&x.id===2&&x.reason==='engine_placement_rejected'),'blocked engine placement is rejected, not success');placementAllowed=true;
const rejectedExtra=teleportCalls-2;
check(rejectedExtra===7&&messages.some(x=>x.event==='teleport_result'&&x.id===2&&x.placement_attempts===8),'fully blocked player landing tries exactly eight collision-checked candidates and fails');
command.teleport={...command.teleport,id:3,target:{...command.teleport.target,serial:999}};update();tick();check(teleportCalls===(2+rejectedExtra),'expired target identity cannot teleport');
const pointIdentity=identity(point,6,13);field(point,'Actor','RootComponent',pointRoot);field(point,'BP_ControlPointVolume_C','Index',2);field(point,'BP_ControlPointVolume_C','Name',0xb08000);set(0xb08000+profile.teleport.literal_text_string_offset,0xb09000);set(0xb08000+profile.teleport.literal_text_string_offset+8,2);set(0xb08000+profile.teleport.literal_text_string_offset+12,2);set(0xb09000,67);vector(pointRoot+0x200,[10000,20000,300]);command.game_state=ptr(gs).toString();field(world,'World','GameState',gs);field(gs,'BP_ConquestGameState_C','ControlPoints',pointList);set(gs+off('BP_ConquestGameState_C','ControlPoints')+8,1);set(pointList,point);
command.teleport={id:4,age_ms:0,kind:'point',target:{...pointIdentity,point_index:2},label:'C'};update();tick();check(teleportCalls===(3+rejectedExtra)&&memory.get(localRoot+0x200)===10000&&memory.get(localRoot+0x210)===400,'objective C uses its actual anchor and local capsule height');
command.teleport={...command.teleport,id:5,label:'A'};update();tick();check(teleportCalls===(3+rejectedExtra),'objective label/index mismatch cannot teleport');
command.teleport={...command.teleport,id:6,label:'C'};set(pointList,enemy);update();tick();check(teleportCalls===(3+rejectedExtra),'objective must still belong to current GameState list');set(pointList,point);
command.teleport={...command.teleport,id:7};command.menu_open=true;update();tick();check(teleportCalls===(3+rejectedExtra),'open menu cannot execute teleport');command.menu_open=false;update();tick();check(teleportCalls===(4+rejectedExtra),'closing menu permits the explicit queued request');
command.teleport={...command.teleport,id:8,age_ms:6000};update();tick();check(teleportCalls===(4+rejectedExtra),'expired one-shot request cannot execute');
command.teleport={...command.teleport,id:9,age_ms:0};field(local,'BP_Character_Base_C','Vehicle',0xdead);update();tick();check(teleportCalls===(4+rejectedExtra),'seated soldier cannot teleport vehicle/body by accident');field(local,'BP_Character_Base_C','Vehicle',0);
command.teleport={...command.teleport,id:10};set(0xb09000,68);update();tick();check(teleportCalls===(4+rejectedExtra),'actual point Name must still agree with label/index');set(0xb09000,67);
command.teleport={...command.teleport,id:11,target:{...command.teleport.target,point_index:0}};field(point,'BP_ControlPointVolume_C','Index',0);update();tick();check(teleportCalls===(5+rejectedExtra),'point C uses its actual Name even when current map ordering/index is different');
command.teleport={id:12,age_ms:0,kind:'player',target:{address:ptr(enemy).toString(),index:3,serial:10,team:1},label:'player'};update();const networkOrigin=[memory.get(localRoot+0x200),memory.get(localRoot+0x208),memory.get(localRoot+0x210)];tick();
const responseHook=hooks.get(base+profile.movement_responses.find(x=>x.function==='Character.ClientMoveResponsePacked').exec_rva),responseState={};responseHook.onEnter.call(responseState,[ptr(local)]);vector(localRoot+0x200,networkOrigin);responseHook.onLeave.call(responseState);check(messages.some(x=>x.event==='teleport_movement_response'&&x.id===12&&x.returned_to_original),'real response observer attributes root reset within the received movement handler');check(memory.get(localRoot+0x200)===networkOrigin[0],'response observer must not overwrite the correction');const observedMessages=messages.filter(x=>x.event==='teleport_movement_response').length;const foreignState={};responseHook.onEnter.call(foreignState,[ptr(enemy)]);responseHook.onLeave.call(foreignState);check(messages.filter(x=>x.event==='teleport_movement_response').length===observedMessages,'foreign pawn responses are not attributed to local teleport');tick();check(messages.some(x=>x.event==='teleport_position_returned'&&x.id===12),'return is reported separately from successful local placement');
// Snapshot/row validation is insufficient: live team can change before the game-thread tick.
const callsBeforeTeamChecks=teleportCalls;
command.teleport={id:13,age_ms:0,kind:'player',target:{address:ptr(enemy).toString(),index:3,serial:10,team:1},label:'player'};
field(eps,'BP_PlayerState_C','TeamID',0);update();tick();
check(teleportCalls===callsBeforeTeamChecks&&messages.some(x=>x.event==='teleport_result'&&x.id===13&&x.reason==='target_not_confirmed_enemy'),'live ally cannot teleport even with a stale enemy command');
command.teleport={...command.teleport,id:14};field(eps,'BP_PlayerState_C','TeamID',-1);update();tick();
check(teleportCalls===callsBeforeTeamChecks,'unknown live target team cannot teleport');
command.teleport={...command.teleport,id:15,target:{...command.teleport.target,team:0}};field(eps,'BP_PlayerState_C','TeamID',1);update();tick();
check(teleportCalls===callsBeforeTeamChecks,'command team and actual target team must agree');
command.teleport={...command.teleport,id:16,target:{...command.teleport.target,team:1}};
field(enemy,'Pawn','PlayerState',0);field(enemy,'BP_Character_Base_C','CurPlayerState',eps);command.teleport.target.team_source='BP_Character_Base_C.CurPlayerState';update();tick();
check(teleportCalls===callsBeforeTeamChecks+1,'confirmed enemy drone pilot uses qualified CurPlayerState relation');
command.teleport={...command.teleport,id:17};field(eps,'BP_PlayerState_C','TeamID',0);update();tick();
check(teleportCalls===callsBeforeTeamChecks+1,'allied drone pilot is rejected by the same live team check');
field(eps,'BP_PlayerState_C','TeamID',1);field(enemy,'Pawn','PlayerState',eps);field(enemy,'BP_Character_Base_C','CurPlayerState',0);
command.teleport=null;command.config.silent=true;set(hs+off('FPVHealthSet','Health')+12,0);update();count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count,'enabled Silent intent cannot affect a dead local soldier');set(hs+off('FPVHealthSet','Health')+12,100);update();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count+1,'qualified living soldier can resume enabled Silent intent');command.config.silent=false;update();
// Component-only obstacle path: actual shipped native hook + script call scopes.
command.config.silent=true;command.config.through_obstacles=true;command.config.fov=10;command.config.aim_distance=500;update();
identity(ability,7,20);identity(mesh,8,30);set(mesh,vt);
const graphHook=hooks.get(base+profile.native.script_body_rva),lineHook=hooks.get(base+profile.obstacle_trace.native_trace_rva);
const sphereHook=hooks.get(base+profile.obstacle_trace.muzzle_trace.native_trace_rva);
function startFire(){const frame=ptr(0xc10000),state={};set(frame.n+0x10,Number(functions['GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire']));graphHook.onEnter.call(state,[ptr(ability),frame,ptr(0xc11000)]);return state;}
function lineTrace(worldContext=ability,reach=[2000,60,60],ignoreTarget=false){
 const start=ptr(0xc20000),end=ptr(0xc21000),ignored=ptr(0xc22000),out=ptr(0xc23000),state={};
 vector(start.n,[0,0,0]);vector(end.n,reach);set(ignored.n+8,ignoreTarget?1:0);set(ignored.n,0xc24000);set(0xc24000,enemy);set(out.n,19);
 let changed=false;lineHook.onEnter.call(state,[ptr(worldContext),start,end,ptr(0),ptr(0),ignored,ptr(0),out]);
 lineHook.onLeave.call(state,{replace:v=>changed=v===1});return{changed,out};
}
function combatCall(hit=ptr(0xc23000),worldContext=ability,chain=true){
 const stack=ptr(0xc30000),locals=ptr(0xc31000),state={};
 set(stack.n+0x10,Number(functions['BFL_Combat_C.ProcessCombatHit']));set(stack.n+0x28,locals.n);
 set(locals.n+296,0);set(locals.n+320,worldContext);
 const offsets=[0,328,592],addresses=[hit.n,0xc34000,0xc35000];
 offsets.forEach((offset,index)=>{const rec=0xc32000+index*24;set(rec,combatPropertyFields.get(offset));set(rec+8,addresses[index]);set(rec+16,index+1<offsets.length?rec+24:0);});
 set(stack.n+profile.obstacle_trace.combat.frame_out_parms,chain?0xc32000:0);
 graphHook.onEnter.call(state,[ptr(0xdead),stack,ptr(0)]);
 const modified=locals.add(296).readU8()===1;
 set(0xc34000,1);set(0xc35000,modified?33:4.95); // Explicit isolated engine-result fixture.
 graphHook.onLeave.call(state);
 return{modified,restored:locals.add(296).readU8()===0};
}
function muzzleTrace({worldContext=ability,ignoreTarget=false,beforeReturn=null}={}){
 const start=ptr(0xc26000),end=ptr(0xc27000),ignored=ptr(0xc28000),out=ptr(0xc29000),state={};
 vector(start.n,[10,0,0]);vector(end.n,componentLocation);set(ignored.n+8,ignoreTarget?1:0);set(ignored.n,0xc2a000);set(0xc2a000,enemy);
 // The actual second query overwrites the camera contact with a world hit.
 set(out.n,45);set(out.n+173,1);set(out.n+184,77);set(out.n+216,77);set(out.n+240,0);
 let changed=false;sphereHook.onEnter.call(state,[ptr(worldContext),start,end,ptr(0),ptr(0),ptr(0),ignored,ptr(0),out]);
 if(beforeReturn)beforeReturn();sphereHook.onLeave.call(state,{replace:v=>changed=v===1});return{changed,out};
}
let fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);let trace=lineTrace();
check(trace.changed&&trace.out.readU8()===73&&componentQueries===1,'owned shot uses engine component collision result instead of intermediate world hit');
check(Math.abs(lastComponentLength-50000)<1e-6,'obstacle query really uses500m in centimetres without an extra lower cap');
let processed=combatCall();check(processed.modified&&processed.restored,'real contact enables existing bIgnoreObstacles only during its own call and restores scratch');
check(messages.some(x=>x.event==='obstacle_combat_processed'&&x.engine_damage===33&&x.valid_target&&x.server_hit==='unverified'),'caller out parameters are resolved for diagnostics without claiming server damage');
processed=combatCall();check(!processed.modified,'same component contact cannot reapply combat bypass');
trace=lineTrace();check(!trace.changed&&componentQueries===1,'one selection cannot produce repeat component hits inside penetration loop');graphHook.onLeave.call(fire);
trace=lineTrace();check(!trace.changed,'a trace outside the synchronous owned fire graph must not be touched');
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace(local);check(!trace.changed,'foreign world context is never rewritten');graphHook.onLeave.call(fire);
componentHit=false;fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();check(!trace.changed&&trace.out.readU8()===19,'engine component miss retains original hit; no invented collision');graphHook.onLeave.call(fire);componentHit=true;
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);field(eps,'BP_PlayerState_C','TeamID',0);trace=lineTrace();check(!trace.changed,'team change after target selection blocks obstacle path');graphHook.onLeave.call(fire);field(eps,'BP_PlayerState_C','TeamID',1);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);command.config.through_obstacles=false;update();trace=lineTrace();check(!trace.changed,'disabling through-obstacles before collision cancels mutation');graphHook.onLeave.call(fire);command.config.through_obstacles=true;update();
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);afterComponent=()=>identity(enemy,3,999);trace=lineTrace();check(!trace.changed,'target lifetime change during component query prevents copying result');graphHook.onLeave.call(fire);afterComponent=null;identity(enemy,3,10);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);command.config.aim_distance=1;update();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();check(!trace.changed,'failed next spread must discard prior valid selection in same graph');graphHook.onLeave.call(fire);command.config.aim_distance=500;update();
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace(ability,[100,0,0]);check(trace.changed,'explicit obstacle mode uses configured component query range rather than native weapon ray length');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace(ability,[2000,60,60],true);check(!trace.changed,'target already ignored by the game is not hit again');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);command.config.fov=1;update();trace=lineTrace();check(!trace.changed,'FOV is checked again at the native collision stage');graphHook.onLeave.call(fire);command.config.fov=10;update();
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);command.menu_open=true;update();trace=lineTrace();check(!trace.changed,'menu opening between selection and trace cancels obstacle path');graphHook.onLeave.call(fire);command.menu_open=false;update();
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);field(weapon,'Actor','Owner',0xdead);trace=lineTrace();check(!trace.changed,'weapon owner change blocks collision rewrite');graphHook.onLeave.call(fire);field(weapon,'Actor','Owner',local);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);const nestedFire=startFire();trace=lineTrace();check(trace.changed,'nested synchronous Trace event inherits selected shot');graphHook.onLeave.call(nestedFire);trace=lineTrace();check(!trace.changed,'nested trace consumption also prevents parent replay');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();processed=combatCall(ptr(0xc23000),0xdead);check(!processed.modified,'foreign helper world context never receives ignore-obstacles');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();set(0xc23000+216,999);processed=combatCall();check(!processed.modified,'helper hit must be the actual copied component contact');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();processed=combatCall(ptr(0xc23000),ability,false);check(!processed.modified,'missing qualified out-parameter chain must fail closed');graphHook.onLeave.call(fire);
fire=startFire();processed=combatCall();check(!processed.modified,'no component contact means no combat bypass');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();field(eps,'BP_PlayerState_C','TeamID',0);processed=combatCall();check(!processed.modified,'live ally change before damage helper blocks bypass');graphHook.onLeave.call(fire);field(eps,'BP_PlayerState_C','TeamID',1);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();const muzzleNested=startFire();let muzzle=muzzleTrace();
check(muzzle.changed&&muzzle.out.readU8()===73,'actual muzzle sweep world hit is replaced by its own engine mesh collision');
processed=combatCall(muzzle.out);check(processed.modified&&processed.restored,'damage receives the verified muzzle contact after the second world trace');
check(!muzzleTrace().changed,'one muzzle contact cannot be applied twice within the shared nested shot');graphHook.onLeave.call(muzzleNested);graphHook.onLeave.call(fire);
check(!muzzleTrace().changed,'muzzle query outside owned fire graph remains untouched');
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);muzzle=muzzleTrace();check(muzzle.changed,'direct muzzle fire branch works without a separate camera line query');graphHook.onLeave.call(fire);
fire=startFire();check(!muzzleTrace().changed,'muzzle rewrite without a selected owned shot is rejected');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace({worldContext:local});check(!muzzle.changed,'foreign muzzle world context is untouched');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace({ignoreTarget:true});check(!muzzle.changed,'muzzle query honors game ignored-target list');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();componentHit=false;muzzle=muzzleTrace();
check(!muzzle.changed&&muzzle.out.readU8()===45,'muzzle mesh miss preserves the real second world hit');
processed=combatCall(trace.out);check(!processed.modified,'failed muzzle collision invalidates the earlier camera contact for damage');graphHook.onLeave.call(fire);componentHit=true;
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace({beforeReturn:()=>field(eps,'BP_PlayerState_C','TeamID',0)});
check(!muzzle.changed,'team change during muzzle sweep prevents collision rewrite');graphHook.onLeave.call(fire);field(eps,'BP_PlayerState_C','TeamID',1);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace();set(muzzle.out.n+240,999);processed=combatCall(muzzle.out);
check(!processed.modified,'muzzle bone mismatch still rejects combat instead of weakening contact guard');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace();set(muzzle.out.n+173,0);processed=combatCall(muzzle.out);
check(!processed.modified,'changed collision flags are rejected even when the engine component contact was non-blocking');graphHook.onLeave.call(fire);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();muzzle=muzzleTrace();
check(muzzle.changed&&muzzle.out.add(173).readU8()===1&&ptr(lastComponentHit).add(173).readU8()===0,'owned bullet endpoint is blocking while the original measured component touch stays unchanged');
// Actual GA graph BreakHitResult + PopExecutionFlowIfNot gate at byte4435.
const crossedWeaponGate=(muzzle.out.add(173).readU8()&1)!==0;
processed=crossedWeaponGate?combatCall(muzzle.out):{modified:false};check(crossedWeaponGate&&processed.modified,'real weapon blocking gate must pass before the existing damage helper is reached');graphHook.onLeave.call(fire);
check((ptr(lastComponentHit).add(173).readU8()&1)===0,'raw native touch reproduces the failed weapon gate from the rejected build');
check([0,8,16].every((v,i)=>muzzle.out.add(16+v).readDouble()===componentLocation[i]),'bullet endpoint preserves actual engine contact location');
componentFlags=2;fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);muzzle=muzzleTrace();check(muzzle.out.add(173).readU8()===3&&ptr(lastComponentHit).add(173).readU8()===2,'bullet classification preserves native initial-overlap bit and query buffer');graphHook.onLeave.call(fire);componentFlags=0;
// Normal mode preserves weapon reach; explicitly requested obstacle mode uses configured range.
command.config.through_obstacles=false;update();set(ability+0x490,500);fire=startFire();const beforeWeaponRange=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();check(countRedirects()===beforeWeaponRange&&!trace.changed,'unreachable target cannot monopolize the Silent selection');graphHook.onLeave.call(fire);set(ability+0x490,50000);command.config.through_obstacles=true;update();
command.config.through_obstacles=true;update();
vector(bones+32,[50000,0,0]);componentLocation=[50000,0,0];fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();
check(trace.changed&&Math.abs(lastComponentLength-50000)<1e-9,'target exactly500m is included in the real component query path');graphHook.onLeave.call(fire);
vector(bones+32,[50000.1,0,0]);componentLocation=[50000.1,0,0];fire=startFire();const beforeOutside=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();
check(!trace.changed&&countRedirects()===beforeOutside,'target beyond500m is excluded before the collision rewrite');graphHook.onLeave.call(fire);
vector(bones+32,[49999,0,0]);componentLocation=[49999,0,0];fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();check(trace.changed,'target just below500m is included');graphHook.onLeave.call(fire);
vector(bones+32,[1000,30,30]);componentLocation=[1000,30,30];
command.config.through_obstacles=false;update();check(!hooks.has(base+profile.obstacle_trace.native_trace_rva),'disabling mode removes global world-trace interception');fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);trace=lineTrace();check(!trace.changed,'default disabled obstacle mode leaves normal collision unchanged');graphHook.onLeave.call(fire);
command.config.through_obstacles=true;update();check(hooks.has(base+profile.obstacle_trace.native_trace_rva),'enabling owned mode installs native trace handler');command.menu_open=true;update();check(!hooks.has(base+profile.obstacle_trace.native_trace_rva),'open menu removes the extra global trace handler');command.menu_open=false;update();check(hooks.has(base+profile.obstacle_trace.native_trace_rva),'closing menu rearms only explicitly requested mode');command.config.through_obstacles=false;update();
check(messages.some(x=>x.event==='obstacle_trace_applied'&&x.server_hit==='unverified'),'diagnostic never reports component query as server-confirmed damage');
const beforeRemoteTeleport=teleportCalls;
command.teleport={id:18,age_ms:0,kind:'player',target:{address:ptr(enemy).toString(),index:3,serial:10,team:1},label:'player'};
field(local,'Actor','Role',2);update();tick();
check(teleportCalls===beforeRemoteTeleport&&messages.some(x=>x.event==='teleport_result'&&x.id===18&&x.reason==='server_authority_required'),'remote teleport rejects before changing physical location instead of reporting local placement');
command.teleport=null;command.config.through_obstacles=true;update();
check(!hooks.has(base+profile.obstacle_trace.native_trace_rva),'client-only obstacle request never installs the collision override');
count=countRedirects();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count,'unbacked obstacle request does not redirect a client-only shot');
command.config.through_obstacles=false;update();script('GA_WeaponFire_C.ApplySpread',ability);check(countRedirects()===count+1,'ordinary Silent retains its existing client-side path');
field(local,'Actor','Role',3);field(enemy,'Actor','Role',3);identity(ehs,81,89);
command.config.silent=false;
let placementBaseline=teleportCalls;
command.teleport={id:19,age_ms:0,kind:'point',target:{...pointIdentity,point_index:0},label:'C'};
placementRule=destination=>destination[0]!==10000||destination[1]!==20000;update();tick();
check(teleportCalls===placementBaseline+2&&memory.get(localRoot+0x200)===10150,'blocked point center uses a nearby engine-accepted landing instead of disabling collision');
tick();check(teleportCalls===placementBaseline+2,'accepted fallback landing is never replayed');
placementBaseline=teleportCalls;placementRule=()=>teleportCalls>=placementBaseline+3;
command.teleport={id:20,age_ms:0,kind:'player',target:{address:ptr(enemy).toString(),index:3,serial:10,team:1},label:'player'};update();tick();
check(teleportCalls===placementBaseline+3&&messages.some(x=>x.event==='teleport_result'&&x.id===20&&x.placement_attempts===3&&x.engine_return),'player landing stops at the first accepted collision-checked alternative');
placementBaseline=teleportCalls;placementRule=()=>false;
afterPlacement=()=>set(localRoot+0x200,memory.get(localRoot+0x200)+1);
command.teleport={...command.teleport,id:21};update();tick();
check(teleportCalls===placementBaseline+1&&messages.some(x=>x.event==='teleport_result'&&x.id===21&&x.state==='uncertain'),'FALSE engine result that changed position is uncertain and must not retry');
tick();check(teleportCalls===placementBaseline+1,'ambiguous placement is never replayed on a later tick');
placementBaseline=teleportCalls;afterPlacement=()=>field(pc,'Controller','Pawn',0xdead);
command.teleport={...command.teleport,id:22};update();tick();
check(teleportCalls===placementBaseline+1,'ownership loss during a rejected candidate aborts the remaining search');
field(pc,'Controller','Pawn',local);placementRule=null;afterPlacement=null;command.teleport=null;
command.config.silent=true;command.config.through_obstacles=true;update();
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);const healthParent=fire,healthNested=startFire();lineTrace();graphHook.onLeave.call(healthNested);
check(!messages.some(x=>x.event==='obstacle_authority_health_observed'),'nested trace return does not report health before the damage graph completes');
set(ehs+off('FPVHealthSet','Health')+12,95);graphHook.onLeave.call(healthParent);
check(messages.some(x=>x.event==='obstacle_authority_health_observed'&&x.health_before===100&&x.health_after===95&&x.health_decrease===5),'authoritative health is observed after the outer owned graph, separately from computed combat damage');
set(ehs+off('FPVHealthSet','Health')+12,100);
fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);lineTrace();graphHook.onLeave.call(fire);
check(messages.some(x=>x.event==='obstacle_authority_health_observed'&&x.health_decrease===0),'computed contact without actual health loss is explicitly reported as zero');
command.config.through_obstacles=false;update();
const droneActor=0xb00000,droneBody=0xb10000,droneClass=0xb20000,droneHealth=0xb30000,droneHC=0xb40000,dronePS=0xb50000;
const droneTarget={...identity(droneActor,30,130),drone:true,team:1,body:identity(droneBody,31,131),kind_class:identity(droneClass,32,132),player_state:ptr(dronePS).toString(),bounds_age_ms:0};
identity(droneHealth,33,133);identity(droneHC,34,134);identity(dronePS,35,135);
set(droneActor+16,droneClass);set(droneBody+32,droneActor);
field(droneActor,'BP_Drone_Base_C','Body',droneBody);field(droneActor,'BP_Drone_Base_C','bIsBroken',0);
field(droneActor,'FPVDrone','HealthComponent',droneHC);field(droneActor,'FPVDrone','HealthSet',droneHealth);
field(droneHC,'FPVHealthComponent','DeathState',0);set(droneHealth+off('FPVHealthSet','Health')+12,100);set(droneHealth+off('FPVHealthSet','MaxHealth')+12,100);
field(droneActor,'Pawn','PlayerState',dronePS);field(dronePS,'PlayerState','PawnPrivate',droneActor);field(dronePS,'BP_PlayerState_C','TeamID',1);
vector(droneBody+profile.drone.component_bounds.origin_offset,[1000,30,30]);vector(droneBody+profile.drone.component_bounds.extent_offset,[17,17,12]);
const savedTargets=command.targets;command.targets=[droneTarget];command.config.drones=false;command.config.silent=true;update();
const droneCount=()=>messages.filter(x=>x.event==='shot_direction_redirected'&&x.target_kind==='drone').length;
let beforeDrone=droneCount();script('GA_WeaponFire_C.ApplySpread',ability);check(droneCount()===beforeDrone,'drone aim is disabled independently of ordinary Silent');
command.config.drones=true;update();const droneResult=script('GA_WeaponFire_C.ApplySpread',ability);
check(droneCount()===beforeDrone+1&&droneResult.readDouble()>1,'real agent redirects toward current live drone bounds without soldier bones');
const droneRejected=reason=>{const before=droneCount();update();script('GA_WeaponFire_C.ApplySpread',ability);check(droneCount()===before,reason);};
field(dronePS,'BP_PlayerState_C','TeamID',0);droneRejected('allied drone cannot receive Silent fire');field(dronePS,'BP_PlayerState_C','TeamID',1);
field(dronePS,'PlayerState','PawnPrivate',enemy);droneRejected('drone lost current possession before shot');field(dronePS,'PlayerState','PawnPrivate',droneActor);
identity(droneBody,31,999);droneRejected('reused body serial rejects drone shot');identity(droneBody,31,131);
field(droneActor,'BP_Drone_Base_C','bIsBroken',1);droneRejected('broken drone cannot be targeted');field(droneActor,'BP_Drone_Base_C','bIsBroken',0);
set(droneHealth+off('FPVHealthSet','Health')+12,0);droneRejected('destroyed drone cannot be targeted');set(droneHealth+off('FPVHealthSet','Health')+12,100);
droneTarget.bounds_age_ms=200;droneRejected('expired drone acquisition cannot be targeted');droneTarget.bounds_age_ms=0;
vector(droneBody+profile.drone.component_bounds.origin_offset,[50000,30,30]);droneRejected('drone does not bypass actual weapon reach');vector(droneBody+profile.drone.component_bounds.origin_offset,[1000,30,30]);
command.config.through_obstacles=true;update();fire=startFire();script('GA_WeaponFire_C.ApplySpread',ability);const droneTrace=lineTrace();graphHook.onLeave.call(fire);
check(!droneTrace.changed,'drone redirects leave the normal engine collision path intact instead of using soldier-only penetration');
command.config.through_obstacles=false;command.config.drones=true;set(ability+16,rangeOwner);set(ability+off('GA_WeaponFire_C','TraceMaxDistance'),10000);update();
field(local,'Actor','Role',2);field(pc,'Actor','Role',2);field(world,'World','AuthorityGameMode',0);
vector(droneBody+profile.drone.component_bounds.origin_offset,[30000,30,30]);
fire=startFire();check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===50000,'own ordinary client fire graph gets actual engine trace range 500m');
const rangeNested=startFire();graphHook.onLeave.call(rangeNested);
check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===50000,'nested Trace return cannot restore the still-active parent range');
const farBefore=droneCount();script('GA_WeaponFire_C.ApplySpread',ability);
check(droneCount()===farBefore+1&&messages.some(x=>x.event==='shot_direction_redirected'&&x.target_kind==='drone'&&x.scoped_range&&x.distance_m>299&&x.native_weapon_range_m===100),'300m drone is selected only inside qualified 500m native engine scope');
const rangeObserver=hooks.get(base+profile.obstacle_trace.native_trace_rva),rangeStart=ptr(0xe00000),rangeEnd=ptr(0xe01000),rangeOut=ptr(0xe02000);
vector(rangeStart.n,[0,0,0]);vector(rangeEnd.n,[memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance')),0,0]);set(rangeOut.n,19);
rangeObserver.onEnter.call({},[ptr(ability),rangeStart,rangeEnd,ptr(0),ptr(0),ptr(0),ptr(0),rangeOut]);
check(messages.some(x=>x.event==='range_engine_trace'&&x.range_m===500)&&rangeOut.readU8()===19&&rangeEnd.readDouble()===50000,'native range observer reads 500m ray without rewriting endpoints or hit results');
command.stop=true;update();interval();check(!messages.some(x=>x.event==='safe_to_detach'),'stop cannot detach while an owned ability range still needs restoration');command.stop=false;update();
graphHook.onLeave.call(fire);
check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===10000&&!hooks.has(base+profile.obstacle_trace.native_trace_rva),'outer return restores native 100m range and removes temporary passive observers');
set(droneHealth+off('FPVHealthSet','Health')+12,80);interval();
check(messages.some(x=>x.event==='range_health_decrease_observed'&&x.distance_m>299&&x.health_after===80&&x.authority==='replicated_client_health'),'far-shot health follow-up is labelled replicated observation rather than a fabricated server acknowledgement');
set(droneHealth+off('FPVHealthSet','Health')+12,100);
set(rangeProperty+0x44,999);fire=startFire();check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===10000,'changed reflected field cannot authorize range write');graphHook.onLeave.call(fire);set(rangeProperty+0x44,off('GA_WeaponFire_C','TraceMaxDistance'));
field(weapon,'Actor','Owner',0xdead);fire=startFire();check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===10000,'foreign weapon cannot gain range');graphHook.onLeave.call(fire);field(weapon,'Actor','Owner',local);
command.config.aim_distance=50;update();fire=startFire();check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===10000,'a shorter selection filter never lowers the native weapon range');graphHook.onLeave.call(fire);command.config.aim_distance=500;update();
set(ability+off('GA_WeaponFire_C','TraceMaxDistance'),70000);fire=startFire();graphHook.onLeave.call(fire);check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===70000,'existing native range beyond requested limit is preserved');set(ability+off('GA_WeaponFire_C','TraceMaxDistance'),10000);
fire=startFire();set(ability+off('GA_WeaponFire_C','TraceMaxDistance'),12345);graphHook.onLeave.call(fire);check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===12345,'independent engine range change is not overwritten by restoration');set(ability+off('GA_WeaponFire_C','TraceMaxDistance'),10000);
command.targets=savedTargets;command.config.drones=false;update();
const oldFarBone=[memory.get(bones+32),memory.get(bones+40),memory.get(bones+48)];vector(bones+32,[50000,0,0]);
fire=startFire();const soldierBefore=messages.filter(x=>x.event==='shot_direction_redirected'&&x.target_kind==='soldier').length;
script('GA_WeaponFire_C.ApplySpread',ability);graphHook.onLeave.call(fire);
check(messages.filter(x=>x.event==='shot_direction_redirected'&&x.target_kind==='soldier').length===soldierBefore+1&&messages.some(x=>x.event==='shot_direction_redirected'&&x.target_kind==='soldier'&&x.distance_m===500&&x.scoped_range),'ordinary soldier at exactly 500m uses the extended real graph range');
check(memory.get(ability+off('GA_WeaponFire_C','TraceMaxDistance'))===10000,'500m soldier graph also restores its 100m native field');vector(bones+32,oldFarBone);
field(local,'Actor','Role',3);field(pc,'Actor','Role',3);field(world,'World','AuthorityGameMode',gameMode);
command.targets=savedTargets;command.config.drones=false;command.config.through_obstacles=false;update();
command.config.fly=true;command.config.silent=false;setMode(ptr(move),1);update();tick();check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===5,'prepare owned flight before session transition');
field(pc,'Controller','Pawn',0xdead);command.stop=true;command.valid=false;update();interval();check(messages.some(x=>x.event==='fly_restore_abandoned'&&x.reason==='expired_owner_during_detach'),'expired pawn can detach without a future game-thread tick');check(memory.get(move+off('CharacterMovementComponent','MovementMode'))===5,'no stale restoration write after possession change');check(messages.some(x=>x.event==='safe_to_detach'),'safe lifecycle detach reported');check(!messages.some(x=>x.event==='agent_error'),'no swallowed runtime exception');console.log(checks+' actual-agent control-flow checks passed (isolated model; no gameplay claim)');
