'use strict';
// options and profile are embedded by the native host. No guessed Arma data.
const m = Process.getModuleByName('FPVKamikazeDrone-Win64-Shipping.exe');
if (m.base.toString() !== options.base) throw new Error('module_base_changed');
const field = (t, n) => profile.types[t].fields[n].offset;
const p = x => ptr(x || '0');
const rd = a => [a.readDouble(), a.add(8).readDouble(), a.add(16).readDouble()];
const wr = (a, v) => v.forEach((x, i) => a.add(i * 8).writeDouble(x));
const sub = (a, b) => a.map((x, i) => x - b[i]);
const norm = a => Math.hypot(...a);
const finite = a => a.every(Number.isFinite);
const unit = a => { const n = norm(a); return n > 1e-9 ? a.map(x => x / n) : [0, 0, 0]; };
const deg = a => a * 180 / Math.PI;
let command = options.command, received = Date.now(), flight = null, flightBlocked = false, previousFly = false;
let stopped = false, failed = false, redirects = 0, ticks = 0, speedCalls = 0, lastReport = 0;
let modifiedSpeedCalls=0,lastBaseSpeed=0,lastEffectiveSpeed=0,lastInput=[0,0,0],ownModeCall=false;
let shotCalls=0,ownedShots=0;
const shotRejects=Object.create(null);
const rejectShot=reason=>{shotRejects[reason]=(shotRejects[reason]||0)+1;};
let lastTeleportId=0,teleportObservation=null;
const survivalProfile=profile.survival;
let god=null,godBlocked=false,godReason='Выключено',godChecked=0;
let ammoHookReady=false,ammoActive=false,ammoReason='Выключено',ammoPrepared='',ammoPrevented=0,ammoMagazine=0,ammoCapacity=0;

const listeners = [];
let syncObstacleTrace=null;
const user = Process.getModuleByName('user32.dll');
const keyState = new NativeFunction(user.getExportByName('GetAsyncKeyState'), 'int16', ['int']);
const foreground = new NativeFunction(user.getExportByName('GetForegroundWindow'), 'pointer', []);
const pressed = key => (keyState(key) & 0x8000) !== 0;
const dispatchers = new Map();
const fn = n => p(options.functions[n]);
function event(object, name, parameters) {
  const f = fn(name); if (f.isNull()) throw new Error('function_missing:' + name);
  const address = object.readPointer().add(profile.native.process_event_slot_bytes).readPointer();
  if (address.compare(m.base) < 0 || address.compare(m.base.add(m.size)) >= 0) throw new Error('event_dispatcher_outside_image');
  let call = dispatchers.get(address.toString());
  if (!call) { call = new NativeFunction(address, 'void', ['pointer', 'pointer', 'pointer']); dispatchers.set(address.toString(), call); }
  const previous=ownModeCall;
  if(name==='CharacterMovementComponent.SetMovementMode')ownModeCall=true;
  try{call(object, f, parameters);}finally{ownModeCall=previous;}
}
function identity(e) {
  try {
  if (!e || !e.address) return false;
  const a = p(e.address), index = a.add(12).readS32();
  if (index !== e.index || (a.add(8).readU32() & 0x18030)) return false;
  const array = m.base.add(profile.object_array_rva), count = array.add(20).readS32();
  if (index < 0 || index >= count) return false;
  const chunk = array.readPointer().add(Math.floor(index / 65536) * 8).readPointer();
  const item = chunk.add((index % 65536) * 24);
  return item.readPointer().equals(a) && item.add(16).readS32() === e.serial;

  } catch (_) { return false; }
}
function liveIdentity(a) {
  try {
  if(a.isNull())return null;
  const index=a.add(12).readS32(),array=m.base.add(profile.object_array_rva),count=array.add(20).readS32();
  if(index<0||index>=count)return null;
  const chunk=array.readPointer().add(Math.floor(index/65536)*8).readPointer(),item=chunk.add((index%65536)*24);
  const e={address:a.toString(),index,serial:item.add(16).readS32()};
  return identity(e)?e:null;

  } catch (_) { return null; }
}
function hostAuthority(c) {
  try{
    if(!c||!c.authority_mode||!identity(c.authority_mode))return false;
    return p(c.local).add(field('Actor','Role')).readU8()===3&&
      p(c.pc).add(field('Actor','Role')).readU8()===3&&
      p(c.world).add(field('World','AuthorityGameMode')).readPointer().equals(p(c.authority_mode.address));
  }catch(_){return false;}
}
function targetPlayerState(entity,e) {
  let state=entity.add(field('Pawn','PlayerState')).readPointer();
  if(state.isNull()&&e.team_source==='BP_Character_Base_C.CurPlayerState')
    state=entity.add(field('BP_Character_Base_C','CurPlayerState')).readPointer();
  if(state.isNull()||(e.player_state&&!state.equals(p(e.player_state))))return null;
  return liveIdentity(state)?state:null;
}
let droneRedirects=0;
const droneGeometryReady=(()=>{
  try{
    const spec=profile.drone?.component_bounds;if(!spec)return false;
    for(let i=0;i<spec.code_hex.length/2;i++)
      if(m.base.add(spec.code_rva+i).readU8()!==parseInt(spec.code_hex.slice(i*2,i*2+2),16))return false;
    return true;
  }catch(_){return false;}
})();
function droneAim(c,e,ps){
  try{
    if(!c.config.drones||!droneGeometryReady||!identity(e)||!identity(e.body)||!identity(e.kind_class)||
       !Number.isFinite(e.bounds_age_ms)||e.bounds_age_ms<0||Date.now()-received+e.bounds_age_ms>150)return null;
    const actor=p(e.address),body=p(e.body.address);
    let cls=actor.add(16).readPointer(),qualified=false;const seen=new Set();
    for(let i=0;i<64&&!cls.isNull()&&!seen.has(cls.toString());i++){
      seen.add(cls.toString());if(cls.equals(p(e.kind_class.address))){qualified=true;break;}
      if(!liveIdentity(cls))return null;cls=cls.add(0x40).readPointer();
    }
    if(!qualified||!actor.add(field('BP_Drone_Base_C','Body')).readPointer().equals(body)||
       !body.add(32).readPointer().equals(actor)||actor.add(field('BP_Drone_Base_C','bIsBroken')).readU8()!==0||
       !ps.add(field('PlayerState','PawnPrivate')).readPointer().equals(actor)||
       !actor.add(field('Pawn','PlayerState')).readPointer().equals(ps))return null;
    const hc=actor.add(field('FPVDrone','HealthComponent')).readPointer(),hs=actor.add(field('FPVDrone','HealthSet')).readPointer();
    if(!liveIdentity(hc)||!liveIdentity(hs)||hc.add(field('FPVHealthComponent','DeathState')).readU8()!==0)return null;
    const health=hs.add(field('FPVHealthSet','Health')+12).readFloat(),maximum=hs.add(field('FPVHealthSet','MaxHealth')+12).readFloat();
    if(!Number.isFinite(health)||health<=0)return null;
    const spec=profile.drone.component_bounds,point=rd(body.add(spec.origin_offset)),extent=rd(body.add(spec.extent_offset));
    if(!finite(point)||!finite(extent)||extent.some(x=>x<=.1||x>=5000)||!identity(e)||!identity(e.body)||
       !actor.add(field('BP_Drone_Base_C','Body')).readPointer().equals(body)||
       !ps.add(field('PlayerState','PawnPrivate')).readPointer().equals(actor))return null;
    return{point,healthFraction:Number.isFinite(maximum)&&maximum>0?Math.max(0,Math.min(1,health/maximum)):2};
  }catch(_){return null;}
}
function teleportTick(c) {
  const request=c.teleport;
  if(!request||!Number.isSafeInteger(request.id)||request.id<=lastTeleportId)return;
  lastTeleportId=request.id;
  const finish=(state,reason,extra={})=>send({event:'teleport_result',id:request.id,generation:c.generation,state,reason,...extra,server_acceptance:'unverified'});
  if(!hostAuthority(c)){finish('rejected','server_authority_required');return;}
  if(Date.now()-received+request.age_ms>5000){finish('rejected','request_expired');return;}
  if(!identity(request.target)){finish('rejected','target_expired');return;}
  const local=p(c.local),target=p(request.target.address);
  if(local.equals(target)){finish('rejected','self_target');return;}
  if(!local.add(field('BP_Character_Base_C','Vehicle')).readPointer().isNull()){finish('rejected','exit_vehicle_required');return;}
  const root=local.add(field('Actor','RootComponent')).readPointer(),targetRoot=target.add(field('Actor','RootComponent')).readPointer();
  if(root.isNull()||targetRoot.isNull()){finish('rejected','root_missing');return;}
  const before=rd(root.add(0x200)),anchor=rd(targetRoot.add(0x200));
  if(!finite(before)||!finite(anchor)){finish('rejected','invalid_position');return;}
  const capsule=local.add(field('Character','CapsuleComponent')).readPointer();
  if(capsule.isNull()){finish('rejected','local_capsule_missing');return;}
  const localScale=rd(capsule.add(0x220));
  if(!finite(localScale)||localScale.some(v=>v<=0||v>10)){finish('rejected','invalid_local_scale');return;}
  const half=capsule.add(field('CapsuleComponent','CapsuleHalfHeight')).readFloat()*localScale[2];
  const radius=capsule.add(field('CapsuleComponent','CapsuleRadius')).readFloat()*Math.max(localScale[0],localScale[1]);
  if(!Number.isFinite(half)||half<1||half>500||!Number.isFinite(radius)||radius<1||radius>500){finish('rejected','invalid_local_capsule');return;}
  let destination,searchRadius,searchAngle=0;
  if(request.kind==='player'){
    const targetState=targetPlayerState(target,request.target);
    if(!targetState){finish('rejected','target_player_state_changed');return;}
    const targetTeam=targetState.add(field('BP_PlayerState_C','TeamID')).readS32();
    if(!Number.isInteger(c.local_team)||c.local_team<0||!Number.isInteger(request.target.team)||
       request.target.team<0||targetTeam!==request.target.team||targetTeam===c.local_team){
      finish('rejected','target_not_confirmed_enemy');return;
    }
    const hc=target.add(field('FPVCharacter','HealthComponent')).readPointer(),hs=target.add(field('FPVCharacter','HealthSet')).readPointer();
    if(hc.isNull()||hs.isNull()||hc.add(field('FPVHealthComponent','DeathState')).readU8()!==0||!(hs.add(field('FPVHealthSet','Health')+12).readFloat()>0)){finish('rejected','target_not_alive');return;}
    const tc=target.add(field('Character','CapsuleComponent')).readPointer();
    if(tc.isNull()){finish('rejected','target_capsule_missing');return;}
    const ts=rd(tc.add(0x220));
    if(!finite(ts)||ts.some(v=>v<=0||v>10)){finish('rejected','invalid_target_scale');return;}
    const th=tc.add(field('CapsuleComponent','CapsuleHalfHeight')).readFloat()*ts[2],tr=tc.add(field('CapsuleComponent','CapsuleRadius')).readFloat()*Math.max(ts[0],ts[1]);
    if(!Number.isFinite(th)||th<1||th>500||!Number.isFinite(tr)||tr<1||tr>500){finish('rejected','invalid_target_capsule');return;}
    const delta=sub(before,anchor),horizontal=Math.hypot(delta[0],delta[1]),gap=radius+tr+50;
    const side=horizontal>1?[delta[0]/horizontal,delta[1]/horizontal]:[1,0];
    destination=[anchor[0]+side[0]*gap,anchor[1]+side[1]*gap,anchor[2]-th+half+10];
    searchRadius=gap;searchAngle=Math.atan2(side[1],side[0]);
  }else if(request.kind==='point'){
    const state=p(c.game_state);
    if(state.isNull()||!p(c.world).add(field('World','GameState')).readPointer().equals(state)){finish('rejected','game_state_changed');return;}
    const list=state.add(field('BP_ConquestGameState_C','ControlPoints')),count=list.add(8).readS32();
    if(count<1||count>64){finish('rejected','objective_list_invalid');return;}
    let member=false;for(let i=0;i<count;i++)if(list.readPointer().add(i*8).readPointer().equals(target)){member=true;break;}
    const index=target.add(field('BP_ControlPointVolume_C','Index')).readS32();
    if(!member||index!==request.target.point_index||!/^[A-E]$/.test(request.label)){finish('rejected','objective_changed');return;}
    const text=target.add(field('BP_ControlPointVolume_C','Name')).readPointer();
    if(text.isNull()){finish('rejected','objective_name_unavailable');return;}
    const literal=text.add(profile.teleport.literal_text_string_offset),length=literal.add(8).readS32(),capacity=literal.add(12).readS32(),chars=literal.readPointer();
    if(length!==2||capacity<length||capacity>4096||chars.isNull()||chars.readU16()!==request.label.charCodeAt(0)||chars.add(2).readU16()!==0){finish('rejected','objective_name_changed');return;}
    destination=[anchor[0],anchor[1],anchor[2]+half+10];
    searchRadius=Math.max(radius*3,150);
  }else{finish('rejected','unknown_target_kind');return;}
  const current=context();
  if(!current||current.generation!==c.generation||!identity(request.target)||!hostAuthority(current)){finish('rejected','context_changed_before_apply');return;}
  if(fn('Actor.K2_TeleportTo').isNull()||fn('Actor.K2_GetActorRotation').isNull()){finish('rejected','teleport_function_unavailable');return;}
  const rotation=Memory.alloc(24);event(local,'Actor.K2_GetActorRotation',rotation);
  const angles=rd(rotation);if(!finite(angles)){finish('rejected','actor_rotation_invalid');return;}
  const candidates=[destination];
  for(let i=request.kind==='player'?1:0;i<8;i++){
    const angle=searchAngle+i*Math.PI/4;
    candidates.push([anchor[0]+Math.cos(angle)*searchRadius,anchor[1]+Math.sin(angle)*searchRadius,destination[2]]);
  }
  const parameters=Memory.alloc(profile.teleport.parameter_size);
  let accepted=false,after=before,attempts=0,placementChangedOnRejection=false,placementContextChanged=false;
  event(p(c.movement),'MovementComponent.StopMovementImmediately',Memory.alloc(1));
  for(const candidate of candidates){
    const live=context();
    if(!live||live.generation!==c.generation||!hostAuthority(live)||!identity(request.target)||
       !local.add(field('Actor','RootComponent')).readPointer().equals(root)||
       !target.add(field('Actor','RootComponent')).readPointer().equals(targetRoot)){
      placementContextChanged=true;break;
    }
    if(request.kind==='player'){
      const state=targetPlayerState(target,request.target);
      if(!state||state.add(field('BP_PlayerState_C','TeamID')).readS32()!==request.target.team||request.target.team===live.local_team){
        placementContextChanged=true;break;
      }
    }
    // A FALSE engine result with an unchanged root is a definite placement
    // rejection, so another nearby collision-checked candidate is safe. Never
    // replay a successful or ambiguous move, including a FALSE result that moved.
    const prior=rd(root.add(0x200));destination=candidate;
    wr(parameters.add(profile.teleport.location_offset),destination);wr(parameters.add(profile.teleport.rotation_offset),angles);parameters.add(profile.teleport.return_offset).writeU8(0);
    event(local,'Actor.K2_TeleportTo',parameters);attempts++;
    accepted=parameters.add(profile.teleport.return_offset).readU8()!==0;after=rd(root.add(0x200));
    placementChangedOnRejection=!accepted&&(!finite(after)||norm(sub(after,prior))>.01);
    if(accepted||placementChangedOnRejection)break;
  }
  const near=finite(after)&&norm(sub(after,destination))<=Math.max(300,radius*4);
  finish(accepted&&near?'applied_local':placementChangedOnRejection||accepted?'uncertain':'rejected',
         placementContextChanged?'context_changed_during_placement':placementChangedOnRejection?'position_changed_despite_rejection':!accepted?'engine_placement_rejected':!near?'position_not_near_destination':'engine_placement_succeeded',
         {before_cm:before,requested_cm:destination,after_cm:after,engine_return:accepted,placement_attempts:attempts,
          placement_search_radius_m:searchRadius/100,displacement_m:norm(sub(after,before))/100});
  if(accepted&&near)teleportObservation={id:request.id,identity:c.local_identity,world:c.world,pc:c.pc,root,before,position:after,at:Date.now(),reports:0,responses:0,network_logs:0,returned:false};
}
function observedPawn(o,pawn){
  try{return !!o&&pawn.equals(p(o.identity.address))&&Date.now()-o.at<=6000&&identity(o.identity)&&
    profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(o.world)))&&
    p(o.pc).add(field('Controller','Pawn')).readPointer().equals(pawn)&&
    pawn.add(field('Actor','RootComponent')).readPointer().equals(o.root);}catch(_){return false;}
}
const installedMovementObservers=[];
for(const response of profile.movement_responses||[]){
  const qualified=fn(response.function),address=m.base.add(response.exec_rva);
  if(qualified.isNull()||!qualified.add(0xd8).readPointer().equals(address))continue;
  listeners.push(Interceptor.attach(address,{
    onEnter(args){
      this.observation=null;
      const o=teleportObservation;if(!observedPawn(o,args[0]))return;
      this.observation=o;this.before=rd(o.root.add(0x200));
    },
    onLeave(){
      const o=this.observation;if(!o||o!==teleportObservation||!observedPawn(o,p(o.identity.address)))return;
      try{
        const after=rd(o.root.add(0x200)),step=norm(sub(after,this.before))/100;
        o.responses++;o.last_response=response.function;o.last_response_at=Date.now();
        const returned=norm(sub(o.position,o.before))>200&&norm(sub(after,o.before))<=100&&step>=2;
        if(o.network_logs<8&&(o.responses===1||step>=1||returned)){
          o.network_logs++;
          send({event:'teleport_movement_response',id:o.id,handler:response.function,elapsed_ms:Date.now()-o.at,
            before_cm:this.before,after_cm:after,handler_displacement_m:step,distance_to_original_m:norm(sub(after,o.before))/100,
            returned_to_original:returned,authority:'observed_client_response_handler_not_server_telemetry'});
        }
      }catch(_){teleportObservation=null;}
    }
  }));
  installedMovementObservers.push(response.function);
}
function observeTeleport(pawn) {
  const o=teleportObservation;
  if(!o||!pawn.equals(p(o.identity.address)))return;
  if(!observedPawn(o,pawn)){teleportObservation=null;return;}
  const elapsed=Date.now()-o.at;
  const position=rd(o.root.add(0x200));
  if(!o.returned&&norm(sub(o.position,o.before))>200&&norm(sub(position,o.before))<=100){
    o.returned=true;
    send({event:'teleport_position_returned',id:o.id,elapsed_ms:elapsed,position_cm:position,
      last_response:o.last_response||null,response_age_ms:o.last_response_at?Date.now()-o.last_response_at:null,
      authority:'local_return_observed_cause_not_inferred'});
  }
  if(elapsed>=(o.reports===0?1000:5000)){
    send({event:'teleport_followup',id:o.id,elapsed_ms:elapsed,position_cm:position,distance_from_landing_m:norm(sub(position,o.position))/100,movement_responses:o.responses,last_response:o.last_response||null,authority:'local_only_movement_or_correction_not_distinguished'});
    if(++o.reports===2)teleportObservation=null;
  }
}
function context(needFocus = true) {
  try {
  if (failed || !command || !command.valid || Date.now() - received + command.age_ms > 150) return null;
  const c = command;
  if(c.local_drone?.ready)return null;
  if (!profile.world_rvas.some(rva => m.base.add(rva).readPointer().equals(p(c.world)))) return null;
  const pc = p(c.pc), local = p(c.local);
  if (!pc.add(field('Controller', 'Pawn')).readPointer().equals(local)) return null;
  if (!identity(c.local_identity)) return null;
  if (!local.add(field('Pawn', 'Controller')).readPointer().equals(pc)) return null;
  const state = pc.add(field('Controller', 'PlayerState')).readPointer();
  if (state.isNull() || state.add(field('BP_PlayerState_C', 'TeamID')).readS32() !== c.local_team) return null;
  const hc = local.add(field('FPVCharacter', 'HealthComponent')).readPointer();
  const hs = local.add(field('FPVCharacter', 'HealthSet')).readPointer();
  if (hc.isNull() || hs.isNull() || hc.add(field('FPVHealthComponent', 'DeathState')).readU8() !== 0) return null;
  const health = hs.add(field('FPVHealthSet', 'Health') + 12).readFloat(); if (!Number.isFinite(health) || health <= 0) return null;
  if (needFocus && (c.menu_open || !foreground().equals(p(c.window)))) return null;
  return c;

  } catch (_) { return null; }
}
function ownedAsc(c){
  const local=p(c.local),asc=local.add(field('FPVCharacter','AbilitySystemComponent')).readPointer();
  return liveIdentity(asc)&&asc.add(32).readPointer().equals(local)?asc:null;
}
function immunityCount(asc,tag){
  const q=Memory.alloc(12);q.writeU32(tag);q.add(4).writeU32(0);
  event(asc,'AbilitySystemComponent.GetGameplayTagCount',q);return q.add(8).readS32();
}
function ownImmunityDuration(record){
  const name='AbilitySystemBlueprintLibrary.GetActiveGameplayEffectTotalDuration';
  const owner=fn(name).add(32).readPointer();
  if(!liveIdentity(owner))return 0;
  const cdo=owner.add(survivalProfile.class_default_object_offset).readPointer();
  if(cdo.isNull()||!cdo.add(16).readPointer().equals(owner)||
     !(cdo.add(8).readU32()&0x10)||(cdo.add(8).readU32()&0x18000))return 0;
  const q=Memory.alloc(12);q.writeS32(record.handle);q.add(4).writeU32(record.handleFlags);
  event(cdo,name,q);return q.add(8).readFloat();
}
function restoreGod(){
  if(!god)return;
  const old=god;
  if(!profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(old.world)))||
     !identity(old.owner)||!identity(old.asc)||!identity(old.authority_mode)||
     p(old.owner.address).add(field('Actor','Role')).readU8()!==3||
     !p(old.world).add(field('World','AuthorityGameMode')).readPointer().equals(p(old.authority_mode.address))||
     !p(old.owner.address).add(field('FPVCharacter','AbilitySystemComponent')).readPointer().equals(p(old.asc.address))){
    god=null;send({event:'god_restore_abandoned',reason:'expired_owner_or_authority'});return;
  }
  const q=Memory.alloc(13);q.writeS32(old.handle);q.add(4).writeU32(old.handleFlags);q.add(8).writeS32(-1);
  event(p(old.asc.address),'AbilitySystemComponent.RemoveActiveGameplayEffect',q);
  god=null;godReason='Выключено';
  send({event:'god_effect_released',handle:old.handle,removed:q.add(12).readU8()!==0,
    remaining_immunity_count:immunityCount(p(old.asc.address),old.tag),scope:'only_own_effect_handle'});
}
function ammoItem(c,requireAuthority=true){
  if(!survivalProfile||!c.survival?.ammo_ready||(requireAuthority&&!hostAuthority(c)))return null;
  const local=p(c.local),quick=local.add(field('FPVCharacter','QuickBar')).readPointer();
  if(!liveIdentity(quick)||!quick.add(32).readPointer().equals(local))return null;
  const slots=quick.add(field('QuickBarComponent','Slots')),n=slots.add(8).readS32(),index=quick.add(field('QuickBarComponent','ActiveSlotIndex')).readS32();
  if(n<1||n>64||index<0||index>=n||slots.readPointer().isNull())return null;
  const item=slots.readPointer().add(index*8).readPointer(),id=liveIdentity(item);
  if(!id||!item.add(32).readPointer().equals(local))return null;
  const stacks=item.add(field('InventoryItemInstance','StatTags')+field('GameplayTagStackContainer','Stacks'));
  const count=stacks.add(8).readS32(),data=stacks.readPointer();if(count<0||count>256||(count>0&&data.isNull()))return null;
  const tags=c.survival.tags,values=new Map();
  if(!tags?.magazine||!tags.capacity||!tags.spare)return null;
  for(let i=0;i<count;i++){
    const at=data.add(i*survivalProfile.stack_stride),tag=at.add(field('GameplayTagStack','Tag'));
    if(tag.add(4).readU32()!==0)continue;
    const name=tag.readU32(),value=at.add(field('GameplayTagStack','StackCount')).readS32();
    if(values.has(name)||value<0||value>1000000)return null;values.set(name,value);
  }
  const capacity=values.get(tags.capacity.index)||0,magazine=values.get(tags.magazine.index)||0;
  if(capacity<1||capacity>1000||magazine>capacity)return null;
  return{item,id,capacity,magazine,tags,key:`${c.generation}:${id.index}:${id.serial}`};
}
function survivalTick(pawn){
  if(!survivalProfile)return;
  const c=context(false),stopping=!!command?.stop;
  if(god&&(!c||stopping||!c.config.god||c.generation!==god.generation||!hostAuthority(c)||
     !p(c.local).equals(p(god.owner.address)))){
    // This qualified ReceiveTick is a game-thread opportunity. Restoration
    // targets only our recorded effect/ASC, even after possession changed.
    restoreGod();
  }
  if(!c||!pawn.equals(p(c.local))||stopping){ammoActive=false;return;}
  if(!c.config.god){godBlocked=false;godReason='Выключено';}
  else if(!hostAuthority(c))godReason='Требуется свой хост';
  else if(!godBlocked){
    const spec=c.survival,asc=ownedAsc(c),effect=spec?.immunity_effect;
    if(!spec?.god_ready||!asc||!identity(effect))godReason='Эффект защиты недоступен';
    else{
      const cls=p(effect.address),cdo=cls.add(survivalProfile.class_default_object_offset).readPointer();
      const tag=spec.tags?.immunity?.index;
      if(cdo.isNull()||!cdo.add(16).readPointer().equals(cls)||
         cdo.add(field('GameplayEffect','DurationPolicy')).readU8()!==1||
         cdo.add(field('GameplayEffect','StackingType')).readU8()!==0||!Number.isInteger(tag))godReason='Эффект защиты не прошёл проверку';
      else{
        if(god&&Date.now()-godChecked>=100){
          godChecked=Date.now();if(ownImmunityDuration(god)!==-1||immunityCount(asc,tag)<=0)restoreGod();
        }
        if(!god){
          const before=immunityCount(asc,tag),q=Memory.alloc(48);
          q.writePointer(cls);q.add(8).writeFloat(1);
          // Exact empty context vtable; native exec creates and releases its own
          // context when the shared data is null (verified 0x50ae791..0x50ae7f3).
          q.add(16).writePointer(m.base.add(survivalProfile.immunity_context_vtable_rva));
          q.add(24).writePointer(ptr(0));q.add(32).writePointer(ptr(0));q.add(40).writeS32(-1);
          event(asc,'AbilitySystemComponent.BP_ApplyGameplayEffectToSelf',q);
          const handle=q.add(40).readS32(),handleFlags=q.add(44).readU32();
          if(handle<0||!(handleFlags&1)){godBlocked=true;godReason='Игра отклонила защиту';}
          else{
            god={owner:c.local_identity,asc:liveIdentity(asc),world:c.world,authority_mode:c.authority_mode,
              generation:c.generation,handle,handleFlags,tag};godChecked=Date.now();
            const after=immunityCount(asc,tag);
            if(after<=before||ownImmunityDuration(god)!==-1){restoreGod();godBlocked=true;godReason='Игра не подтвердила защиту';}
            else{godReason='Активно';send({event:'god_effect_applied',handle,immunity_before:before,immunity_after:after,
              path:'native_infinite_GE_DamageImmunity_on_own_authoritative_ASC',gameplay:'incoming_damage_test_pending'});}
          }
        }
      }
    }
  }
  ammoActive=false;
  if(!c.config.infinite_ammo){ammoPrepared='';ammoReason='Выключено';return;}
  if(!hostAuthority(c)){ammoReason='Требуется свой хост';return;}
  if(!ammoHookReady){ammoReason='Расход патронов не прошёл проверку';return;}
  let current=ammoItem(c);if(!current){ammoReason='Ожидает активного оружия с магазином';return;}
  if(ammoPrepared!==current.key){
    if(current.magazine<current.capacity){
      const q=Memory.alloc(12);q.writeU32(current.tags.magazine.index);q.add(4).writeU32(0);q.add(8).writeS32(current.capacity-current.magazine);
      event(current.item,'InventoryItemInstance.AddStatTagStack',q);current=ammoItem(context(false)||{});
      if(!current||current.magazine!==current.capacity){ammoReason='Игра не подтвердила заполнение магазина';return;}
    }
    ammoPrepared=current.key;send({event:'ammo_inventory_qualified',magazine:current.magazine,capacity:current.capacity,
      scope:'own_active_authoritative_inventory_item'});
  }
  ammoActive=true;ammoReason='Активно';ammoMagazine=current.magazine;ammoCapacity=current.capacity;
}
if(survivalProfile&&!fn('InventoryItemInstance.RemoveStatTagStack').isNull()&&!fn('InventoryItemInstance.AddStatTagStack').isNull()){
  const spec=survivalProfile.ammo_guard,site=m.base.add(spec.rva),bytes=spec.prefix_hex.match(/../g).map(v=>parseInt(v,16));
  if(bytes.every((v,i)=>site.add(i).readU8()===v)){
    // Mid-function hook only: native FFrame parameters have already been parsed.
    // R14=item, RBX=FName tag, R8D=count. The following jle skips the whole
    // FastArray removal for count0; no onLeave hook on an interior instruction.
    listeners.push(Interceptor.attach(site,{onEnter(){
      if(!command?.config?.infinite_ammo||command.stop)return;
      try{
        const c=context(false);if(!c||!hostAuthority(c))return;
        const current=ammoItem(c),count=this.context[spec.count_register].toInt32();
        if(!current||count<=0||count>100000||!this.context[spec.item_register].equals(current.item))return;
        const tag=this.context[spec.tag_register];
        if(!tag.equals(ptr(current.tags.magazine.index))&&!tag.equals(ptr(current.tags.spare.index)))return;
        this.context[spec.count_register]=ptr(0);ammoPrevented++;
        if(ammoPrevented<=10||ammoPrevented%50===0)send({event:'ammo_consumption_prevented',requested_count:count,
          magazine_before:current.magazine,capacity:current.capacity,scope:'own_active_server_inventory'});
      }catch(e){reportError(e);}
    }}));ammoHookReady=true;
  }
}
function restoreFlight() {
  if (!flight) return;
  const old = flight; flight = null;
  if (!profile.world_rvas.some(rva => m.base.add(rva).readPointer().equals(p(old.world))) || !p(old.pc).add(field('Controller', 'Pawn')).readPointer().equals(p(old.identity.address))) { send({event: 'fly_restore_abandoned', reason: 'session_or_control_changed'}); return; }
  // Never write a previous pawn after session transition, death or address reuse.
  if (!identity(old.identity)) { send({event: 'fly_restore_abandoned', reason: 'owner_expired'}); return; }
  if(!hostAuthority({local:old.identity.address,pc:old.pc,world:old.world,authority_mode:old.authority_mode})){
    send({event:'fly_restore_abandoned',reason:'authority_changed'});return;
  }
  const local = p(old.identity.address), hc = local.add(field('FPVCharacter', 'HealthComponent')).readPointer();
  if (hc.isNull() || hc.add(field('FPVHealthComponent', 'DeathState')).readU8() !== 0) return;
  if (!local.add(field('Character', 'CharacterMovement')).readPointer().equals(old.move)) return;
  if (old.move.add(field('CharacterMovementComponent', 'MovementMode')).readU8() !== 5) return;
  const params = Memory.alloc(2); params.writeU8(3); params.add(1).writeU8(0);
  event(old.move, 'CharacterMovementComponent.SetMovementMode', params);
  send({event: 'fly_restored', mode: 'falling'});
}
function reportError(e) { if (!failed) send({event: 'agent_error', error: String(e), stack:String(e?.stack||''), thread:Process.getCurrentThreadId(), generation:command?.generation, restart_required: false, recovery:'host_retire_then_reconnect'}); failed = true; command = null; }
function control() {
  recv('control', msg => {
    command = msg.payload;
    received = Date.now();
    if(syncObstacleTrace)syncObstacleTrace();
    control();
  });
}
control();
const oldMax = new NativeFunction(m.base.add(profile.native.get_max_speed_rva), 'float', ['pointer']);
const replacement = new NativeCallback(function (move) {
  const base = oldMax(move);
  // Reject other components and inactive requests before full ownership reads.
  if(!command?.config||!(command.config.fly||command.config.speed)||!move.equals(p(command.movement)))return base;
  try {
    const c = context();
    if (!c || !hostAuthority(c) || !move.equals(p(c.movement)) || !(base > 0)) return base;
    speedCalls++;
    let effective=base;
    if (flight && c.config.fly && move.equals(flight.move)) effective=Math.max(1,Math.min(20,c.config.fly_speed))*100;
    else if(c.config.speed&&[1,2,3,4].includes(move.add(field('CharacterMovementComponent','MovementMode')).readU8()))effective=base*Math.max(1,Math.min(3,c.config.multiplier));
    lastBaseSpeed=base/100;lastEffectiveSpeed=effective/100;if(effective!==base)modifiedSpeedCalls++;return effective;
  } catch (e) { reportError(e); }
  return base;
}, 'float', ['pointer']);
Interceptor.replace(m.base.add(profile.native.get_max_speed_rva), replacement);
function movementTick(pawn){
        observeTeleport(pawn);
        if (flight && pawn.equals(p(flight.identity.address))) {
          const c = context();
          if (!c || !hostAuthority(c) || !c.config.fly || !p(c.local).equals(pawn)) restoreFlight();
        }
        const c = context();
        if (!c || !pawn.equals(p(c.local))) return;
        ticks++;
        teleportTick(c);
        if(!hostAuthority(c))return;
        if (!c.config.fly) { previousFly = false; flightBlocked = false; return; }
        if (!previousFly) flightBlocked = false;
        previousFly = true;
        if (flightBlocked) return;
        const move = p(c.movement), local = p(c.local);
        if (!local.add(field('Character', 'CharacterMovement')).readPointer().equals(move)) return;
        const mode = move.add(field('CharacterMovementComponent', 'MovementMode')).readU8();
        if (flight && mode !== 5) { flight = null; flightBlocked = true; send({event: 'fly_disabled', reason: 'engine_changed_mode', mode, rearm: 'explicit_off_then_on'}); return; }
        if (!flight) {
          if (![1, 2, 3].includes(mode)) return;
          const params = Memory.alloc(2); params.writeU8(5); params.add(1).writeU8(0);
          event(move, 'CharacterMovementComponent.SetMovementMode', params);
          if (move.add(field('CharacterMovementComponent', 'MovementMode')).readU8() !== 5) return;
          flight = {move, identity: c.local_identity, world: c.world, pc: c.pc,authority_mode:c.authority_mode};
          send({event: 'fly_applied', previous_mode: mode});
        }
        const rotation = rd(p(c.pc).add(field('Controller', 'ControlRotation'))), yaw = rotation[1] * Math.PI / 180;
        const f = Number(pressed(0x57)) - Number(pressed(0x53)), r = Number(pressed(0x44)) - Number(pressed(0x41)), z = Number(pressed(0x20)) - Number(pressed(0x11));
        const dir = unit([Math.cos(yaw) * f - Math.sin(yaw) * r, Math.sin(yaw) * f + Math.cos(yaw) * r, z]);
        lastInput=[f,r,z];
        // Replace this pawn's accumulated input only while the owned fly mode is active.
        wr(local.add(field('Pawn', 'ControlInputVector')), [0, 0, 0]);
        if (norm(dir) === 0) event(move, 'MovementComponent.StopMovementImmediately', Memory.alloc(1));
        else { const params = Memory.alloc(32); wr(params, dir); params.add(24).writeFloat(1); params.add(28).writeU8(0); event(local, 'Pawn.AddMovementInput', params); }

}
// Exact native target resolved from the reflected thunk's vtable call (0x638).
listeners.push(Interceptor.attach(m.base.add(profile.native.set_movement_mode_rva),{
 onEnter(args){this.observe=false;try{const c=context(false);if(!c||!args[0].equals(p(c.movement)))return;this.move=args[0];this.before=this.move.add(field('CharacterMovementComponent','MovementMode')).readU8();this.requested=args[1].toInt32();this.own=ownModeCall;this.caller=this.returnAddress.sub(m.base).toString();this.observe=true;}catch(e){reportError(e);}},
 onLeave(){if(!this.observe)return;try{const mode=this.move.add(field('CharacterMovementComponent','MovementMode')).readU8();if(mode!==this.before)send({event:'movement_mode_changed',before:this.before,requested:this.requested,after:mode,own_call:this.own,caller_rva:this.caller});}catch(e){reportError(e);}}
}));
// Optional exact-build component-only trace for the selected local Silent shot.
// The engine computes a real mesh collision/FHitResult; no hit actor, bone or
// damage is fabricated. Intermediate world geometry is absent from this query.
const fireFrames=new Map();
const fireGraph=fn('GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire');
const traceProfile=profile.obstacle_trace;
let obstacleTraceReady=false,obstacleTraceHook=null,obstacleTraceObserved=0,obstacleTraceCalls=0,obstacleTraceHits=0;
let obstacleMuzzleHits=0;
const obstacleRejects=Object.create(null);
const rejectObstacle=reason=>{obstacleRejects[reason]=(obstacleRejects[reason]||0)+1;};
function ownedFire(c,ability,weaponIdentity){
  return c&&identity(weaponIdentity)&&ability.add(0x5a0).readPointer().equals(p(weaponIdentity.address))&&
    p(weaponIdentity.address).add(field('Actor','Owner')).readPointer().equals(p(c.local));
}
// Scoped engine range: both real world traces consume this exact reflected field.
// Restore the owned ability after the synchronous graph, including nested Trace entries.
const rangeScopes=new Map(),rangeHealth=new Map();let rangeHooks=[],rangeApplied=0,rangeRestored=0,rangeSequence=0,rangeTraceCalls=0;
function qualifyShotRange(){
  try{
    const spec=profile.shot_range;if(!spec||fireGraph.isNull()||fireGraph.add(0x68).readS32()!==spec.graph_bytes||
      fireGraph.add(0xb0).readU32()!==spec.graph_flags)return null;
    const owner=fireGraph.add(32).readPointer(),ownerId=liveIdentity(owner),script=fireGraph.add(0x60).readPointer();
    if(!ownerId||script.isNull())return null;
    const prop=script.add(spec.field_references[0]).readPointer();
    if(prop.isNull()||spec.field_references.some(offset=>!script.add(offset).readPointer().equals(prop))||
      prop.add(0x44).readS32()!==field('GA_WeaponFire_C','TraceMaxDistance')||prop.add(0x34).readS32()!==4)return null;
    let cur=owner.add(0x50).readPointer(),found=false;const seen=new Set();
    while(!cur.isNull()&&!seen.has(cur.toString())&&seen.size<512){if(cur.equals(prop)){found=true;break;}seen.add(cur.toString());cur=cur.add(0x18).readPointer();}
    return found?{owner,ownerId,prop}:null;
  }catch(_){return null;}
}
const shotRangeContract=qualifyShotRange();
function rangeScopeFor(ability){const record=rangeScopes.get(ability.toString());return record&&record.thread===Process.getCurrentThreadId()?record:null;}
function installRangeObservers(){
  if(rangeHooks.length)return;
  const installed=[];
  try{
    for(const stage of [{...traceProfile,phase:'aim'},{...traceProfile.muzzle_trace,phase:'muzzle'}]){
      const site=m.base.add(stage.callsite_rva);
      if(site.readU8()!==0xe8||!site.add(5).add(site.add(1).readS32()).equals(m.base.add(stage.native_trace_rva)))throw Error('range_trace_contract');
      installed.push(Interceptor.attach(m.base.add(stage.native_trace_rva),{onEnter(args){
        try{
          const record=rangeScopeFor(args[0]);if(!record||!identity(record.identity))return;
          const start=rd(args[1]),end=rd(args[2]);if(!finite(start)||!finite(end))return;
          const meters=norm(sub(end,start))/100;rangeTraceCalls++;
          send({event:'range_engine_trace',shot:record.id,phase:stage.phase,range_m:meters,
            native_range_m:record.before/100,effective_range_m:record.applied/100,path:'unmodified_engine_world_collision'});
        }catch(_){/* Observation failure never changes a collision result. */}
      }}));
    }
    rangeHooks=installed;
  }catch(e){for(const hook of installed)hook.detach();throw e;}
}
function beginShotRange(ability){
  const c=context();if(!shotRangeContract||!c?.config.silent||c.config.through_obstacles||!identity(shotRangeContract.ownerId)||
    shotRangeContract.prop.add(0x44).readS32()!==field('GA_WeaponFire_C','TraceMaxDistance')||shotRangeContract.prop.add(0x34).readS32()!==4)return null;
  const abilityId=liveIdentity(ability),weaponId=liveIdentity(ability.add(0x5a0).readPointer());
  if(!abilityId||!ownedFire(c,ability,weaponId))return null;
  let cls=ability.add(16).readPointer(),good=false;const seen=new Set();
  for(let i=0;i<64&&!cls.isNull()&&!seen.has(cls.toString());i++){
    seen.add(cls.toString());if(cls.equals(shotRangeContract.owner)){good=true;break;}
    if(!liveIdentity(cls))return null;cls=cls.add(0x40).readPointer();
  }
  if(!good)return null;
  const key=ability.toString(),active=rangeScopes.get(key);
  if(active){
    if(active.thread!==Process.getCurrentThreadId()||active.generation!==c.generation||!identity(active.identity))return null;
    active.refs++;return active;
  }
  const address=ability.add(field('GA_WeaponFire_C','TraceMaxDistance')),before=address.readFloat();
  const applied=Math.max(1,Math.min(profile.shot_range.max_m,c.config.aim_distance))*100;
  if(!Number.isFinite(before)||before<=0||before>1e7||!Number.isFinite(applied)||applied<=before)return null;
  installRangeObservers();
  const record={id:++rangeSequence,key,ability,identity:abilityId,weaponId,thread:Process.getCurrentThreadId(),
    address,before,applied,generation:c.generation,refs:1,selection:null};
  try{address.writeFloat(applied);rangeScopes.set(key,record);rangeApplied++;}
  catch(e){if(!rangeScopes.size){for(const hook of rangeHooks)hook.detach();rangeHooks=[];}throw e;}
  send({event:'range_scope_applied',shot:record.id,native_range_m:before/100,effective_range_m:applied/100,server_hit:'unverified'});
  return record;
}
function endShotRange(record){
  if(rangeScopes.get(record.key)!==record||--record.refs>0)return;
  rangeScopes.delete(record.key);
  try{
    if(identity(record.identity)&&record.address.readFloat()===record.applied){record.address.writeFloat(record.before);rangeRestored++;}
    else send({event:'range_restore_abandoned',shot:record.id,reason:'ability_expired_or_range_changed'});
    const shot=record.selection;
    if(shot&&shot.distance_m>record.before/100&&identity(shot.entity)&&identity(shot.healthIdentity)){
      const key=`${shot.entity.index}:${shot.entity.serial}`;
      if(!rangeHealth.has(key)){
        if(rangeHealth.size>=128)rangeHealth.delete(rangeHealth.keys().next().value);
        rangeHealth.set(key,{...shot,shot:record.id,generation:record.generation,at:Date.now()});
      }
    }
  }finally{
    if(!rangeScopes.size){for(const hook of rangeHooks)hook.detach();rangeHooks=[];}
  }
}
function observeRangeHealth(){
  const c=context(false),now=Date.now();
  for(const [key,shot]of rangeHealth){
    if(!c||c.generation!==shot.generation||now-shot.at>3000||!identity(shot.entity)||!identity(shot.healthIdentity)){
      rangeHealth.delete(key);continue;
    }
    if(!p(shot.entity.address).add(field(shot.entity.drone?'FPVDrone':'FPVCharacter','HealthSet')).readPointer().equals(p(shot.healthIdentity.address))){rangeHealth.delete(key);continue;}
    const after=p(shot.healthIdentity.address).add(field('FPVHealthSet','Health')+12).readFloat();
    if(Number.isFinite(after)&&after<shot.before){
      send({event:'range_health_decrease_observed',shot:shot.shot,target_index:shot.entity.index,
        target_kind:shot.entity.drone?'drone':'soldier',distance_m:shot.distance_m,health_before:shot.before,health_after:after,
        authority:hostAuthority(c)?'host_health':'replicated_client_health',causality:'temporal_observation_not_exclusive_attribution'});
      rangeHealth.delete(key);
    }
  }
}
function enterFire(ability){
  const c=context();if(!c||!hostAuthority(c)||!c.config.silent||!c.config.through_obstacles||!obstacleTraceReady)return null;
  const weaponIdentity=liveIdentity(ability.add(0x5a0).readPointer()),abilityIdentity=liveIdentity(ability);
  if(!abilityIdentity||!ownedFire(c,ability,weaponIdentity))return null;
  const thread=Process.getCurrentThreadId(),stack=fireFrames.get(thread)||[];
  // Trace is a synchronous event which may re-enter the same ubergraph. Share
  // the one-shot selection, including its consumed state, only with that parent.
  const parent=stack.length?stack[stack.length-1]:null;
  const frame={thread,ability,abilityIdentity,weaponIdentity,generation:c.generation,
    selection:parent&&parent.ability.equals(ability)?parent.selection:null};
  stack.push(frame);fireFrames.set(thread,stack);return frame;
}
function leaveFire(frame){
  const stack=fireFrames.get(frame.thread);
  if(!stack||stack[stack.length-1]!==frame){fireFrames.delete(frame.thread);return;}
  const shot=frame.selection;
  const parent=stack.length>1?stack[stack.length-2]:null;
  stack.pop();if(!stack.length)fireFrames.delete(frame.thread);
  try{
  if(shot?.contact&&!shot.healthReported&&parent?.selection!==shot){
    shot.healthReported=true;
    const c=context(false);
    if(c&&hostAuthority(c)&&identity(shot.entity)&&ownedFire(c,frame.ability,frame.weaponIdentity)){
      const target=p(shot.entity.address),healthSet=target.add(field('FPVCharacter','HealthSet')).readPointer();
      if(healthSet.equals(shot.healthSet)&&identity(shot.healthIdentity)){
        const after=healthSet.add(field('FPVHealthSet','Health')+12).readFloat();
        if(Number.isFinite(shot.healthBefore)&&Number.isFinite(after)&&target.add(field('Actor','Role')).readU8()===3)
          send({event:'obstacle_authority_health_observed',target_index:shot.entity.index,
            health_before:shot.healthBefore,health_after:after,health_decrease:shot.healthBefore-after,
            scope:'authoritative_health_around_owned_fire_graph',
            causality:'health_observation_not_a_remote_client_acknowledgement'});
      }
    }
  }
  }catch(e){send({event:'obstacle_health_observation_unavailable',error:String(e)});}
}
function currentFire(){
  const stack=fireFrames.get(Process.getCurrentThreadId());return stack?.[stack.length-1]||null;
}
function obstacleTarget(c,frame,shot,allowConsumed=false){
  if(!c?.config.silent||!hostAuthority(c)||!c.config.through_obstacles||c.local_team<0||!shot||(!allowConsumed&&shot.consumed)||Date.now()-shot.at<0||Date.now()-shot.at>150||
     c.generation!==frame.generation||!identity(frame.abilityIdentity)||!ownedFire(c,frame.ability,frame.weaponIdentity))return false;
  const e=shot.entity;if(!identity(e)||e.team<0||e.team===c.local_team)return false;
  const entity=p(e.address),state=targetPlayerState(entity,e),mesh=entity.add(field('Character','Mesh')).readPointer();
  if(!state||state.add(field('BP_PlayerState_C','TeamID')).readS32()!==e.team||!mesh.equals(p(e.mesh)))return false;
  if((!mesh.add(field('SkinnedMeshComponent','SkinnedAsset')).readPointer().equals(p(e.asset))&&
      !mesh.add(field('SkinnedMeshComponent','SkeletalMesh')).readPointer().equals(p(e.asset)))||
     Math.abs(mesh.add(field('SkeletalMeshComponent','LastPoseTickFrame')).readU32()-e.pose_frame)>12||
     Date.now()-received+e.pose_age_ms>150)return false;
  const hc=entity.add(field('FPVCharacter','HealthComponent')).readPointer(),hs=entity.add(field('FPVCharacter','HealthSet')).readPointer();
  return !hc.isNull()&&!hs.isNull()&&hc.add(field('FPVHealthComponent','DeathState')).readU8()===0&&
    hs.add(field('FPVHealthSet','Health')+12).readFloat()>0;
}
const combatFunction=fn('BFL_Combat_C.ProcessCombatHit');
let combatProperties=null,obstacleCombatCalls=0,lastWeaponRangeM=0;
function qualifyCombatProperties(){
  if(combatFunction.isNull()||!traceProfile?.combat)return null;
  const properties=new Map();let next=combatFunction.add(0x50).readPointer(),count=0;
  while(!next.isNull()&&count++<256){
    if(properties.has(next.toString()))return null;
    properties.set(next.toString(),{pointer:next,offset:next.add(0x44).readS32(),size:next.add(0x34).readS32(),flags:next.add(0x38).readU32()});
    next=next.add(0x18).readPointer();
  }
  if(!next.isNull())return null;
  for(const [offset,size]of traceProfile.combat.parameter_fields)
    if(![...properties.values()].some(p=>p.offset===offset&&p.size===size&&(p.flags&0x80)!==0))return null;
  return properties;
}
function combatReferences(frame){
  if(!combatProperties)return null;
  const references=new Map(),seen=new Set();let rec=frame.add(traceProfile.combat.frame_out_parms).readPointer();
  while(!rec.isNull()&&seen.size<32){
    if(seen.has(rec.toString()))return null;seen.add(rec.toString());
    const property=combatProperties.get(rec.readPointer().toString());if(!property)return null;
    // FProperty offsets/size must still match the qualified property instance.
    if(property.pointer.add(0x44).readS32()!==property.offset||property.pointer.add(0x34).readS32()!==property.size)return null;
    references.set(property.offset,rec.add(8).readPointer());rec=rec.add(16).readPointer();
  }
  return rec.isNull()?references:null;
}
function enterObstacleCombat(stack){
  const frame=currentFire();if(!frame)return null;
  const c=context(),shot=frame.selection,spec=traceProfile.combat;
  if(!obstacleTarget(c,frame,shot,true)||!shot.consumed||!shot.contact||shot.combatUsed)return null;
  const locals=stack.add(0x28).readPointer();if(locals.isNull()||!locals.add(spec.world_context_offset).readPointer().equals(frame.ability))return null;
  const refs=combatReferences(stack),hit=refs?.get(spec.hit_offset);
  if(!hit||hit.isNull()){rejectObstacle('combat_hit_reference_unavailable');return null;}
  const contact=shot.contact;
  if((hit.add(spec.blocking_offset).readU8()&3)!==contact.flags||hit.add(spec.reference_weak_offset).readS32()!==contact.reference||
     hit.add(spec.reference_weak_offset+4).readS32()!==contact.serial||
     hit.add(spec.component_weak_offset).readS32()!==contact.component||
     hit.add(spec.component_weak_offset+4).readS32()!==contact.componentSerial||
     hit.add(spec.bone_offset).readU32()!==contact.bone){rejectObstacle('combat_contact_changed');return null;}
  const flag=locals.add(spec.ignore_offset),before=flag.readU8();if(before!==0&&before!==1)return null;
  const changed={flag,before,refs,target:shot.entity.index,phase:contact.phase};
  // Existing game parameter, only for this real, owned, validated contact.
  // No health, damage amount, world geometry or RPC data is manufactured.
  flag.writeU8(1);shot.combatUsed=true;obstacleCombatCalls++;
  return changed;
}
function leaveObstacleCombat(call){
  call.flag.writeU8(call.before); // caller-owned FFrame scratch, not a persistent actor field
  const spec=traceProfile.combat,valid=call.refs.get(spec.valid_target_offset),damage=call.refs.get(spec.damage_offset);
  send({event:'obstacle_combat_processed',target_index:call.target,
    contact_phase:call.phase,
    valid_target:valid&&!valid.isNull()?valid.readU8()!==0:null,
    engine_damage:damage&&!damage.isNull()?damage.readDouble():null,
    path:'game_bIgnoreObstacles_for_real_owned_component_hit',server_hit:'unverified'});
}
try{combatProperties=qualifyCombatProperties();}catch(_){combatProperties=null;}

if(traceProfile&&combatProperties&&!fireGraph.isNull()&&!fn('PrimitiveComponent.K2_LineTraceComponent').isNull()&&
   !fn('KismetSystemLibrary.LineTraceSingleForObjects').isNull()&&
   !fn('KismetSystemLibrary.SphereTraceSingleForObjects').isNull()&&traceProfile.muzzle_trace){
  const stages=[{...traceProfile,phase:'aim',complex_argument:4,ignored_argument:5,out_hit_argument:7},
    {...traceProfile.muzzle_trace,phase:'muzzle'}];
  const qualified=stages.every(stage=>{const site=m.base.add(stage.callsite_rva);
    return site.readU8()===0xe8&&site.add(5).add(site.add(1).readS32()).equals(m.base.add(stage.native_trace_rva));});
  if(qualified){
    const installStage=stage=>Interceptor.attach(m.base.add(stage.native_trace_rva),{
      onEnter(args){
        this.obstacle=null;
        try{
          const frame=currentFire();
          if(!frame||!args[0].equals(frame.ability))return;
          const c=context();
          obstacleTraceObserved++;
          const muzzle=stage.phase==='muzzle';
          if(!obstacleTarget(c,frame,frame.selection,muzzle)){rejectObstacle('selection_unavailable');return;}
          // Some fire branches trace from the muzzle directly; others first
          // acquire an aim point from the camera. Both share one muzzle budget.
          if(muzzle&&(frame.selection.muzzleAttempted||frame.selection.combatUsed))return;
          const shot=frame.selection,start=rd(args[1]),end=rd(args[2]),length=norm(sub(end,start));
          if(!finite(start)||!finite(end)||!Number.isFinite(length)||length<=0||length>1e7||args[stage.out_hit_argument].isNull())return;
          const pov=p(c.camera_manager).add(field('PlayerCameraManager','CameraCachePrivate')).add(field('CameraCacheEntry','POV'));
          const rotation=rd(pov.add(field('MinimalViewInfo','Rotation'))),pitch=rotation[0]*Math.PI/180,yaw=rotation[1]*Math.PI/180;
          const forward=[Math.cos(pitch)*Math.cos(yaw),Math.cos(pitch)*Math.sin(yaw),Math.sin(pitch)];
          if(!finite(rotation)||Echo.math.angleDegrees(sub(shot.point,start),forward)>Math.max(1,Math.min(90,c.config.fov))/2){rejectObstacle('shot_fov');return;}
          const distance=norm(sub(shot.point,start)),queryLength=Math.max(1,Math.min(500,c.config.aim_distance))*100;
          if(distance>queryLength){rejectObstacle('shot_range');return;}
          // Do not hit the same actor again during the game's penetration loop.
          const ignored=args[stage.ignored_argument];if(ignored.isNull())return;
          const count=ignored.add(8).readS32();if(count<0||count>256)return;
          for(let i=0;i<count;i++)if(ignored.readPointer().add(i*8).readPointer().equals(p(shot.entity.address))){rejectObstacle('target_already_ignored');return;}
          if(muzzle){shot.muzzleAttempted=true;shot.contact=null;}
          this.obstacle={frame,shot,start,end:start.map((v,i)=>v+unit(sub(shot.point,start))[i]*queryLength),originalLength:length,
            output:args[stage.out_hit_argument],complex:(args[stage.complex_argument].toInt32()&1)!==0};
        }catch(e){rejectObstacle('capture_error');send({event:'obstacle_trace_error',phase:'capture',error:String(e)});}
      },
      onLeave(result){
        const captured=this.obstacle;if(!captured)return;
        try{
          const {frame,shot,start,end,output,complex,originalLength}=captured,c=context();
          const muzzle=stage.phase==='muzzle';
          if(frame.selection!==shot||!obstacleTarget(c,frame,shot,muzzle)){rejectObstacle('context_changed');return;}
          obstacleTraceCalls++;
          const params=Memory.alloc(traceProfile.component_params_size);
          wr(params.add(traceProfile.component_start),start);wr(params.add(traceProfile.component_end),end);
          params.add(traceProfile.component_complex).writeU8(complex?1:0);
          event(p(shot.entity.mesh),'PrimitiveComponent.K2_LineTraceComponent',params);
          if(params.add(traceProfile.component_return).readU8()===0){rejectObstacle('component_miss');return;}
          const location=rd(params.add(traceProfile.component_location));
          if(!finite(location)||norm(sub(location,start))>norm(sub(end,start))+.01||norm(sub(location,start))/100>Math.max(1,Math.min(500,c.config.aim_distance))||!obstacleTarget(context(),frame,shot,muzzle)){
            rejectObstacle('invalid_component_result');return;
          }
          const hit=params.add(traceProfile.component_hit),meshIdentity=liveIdentity(p(shot.entity.mesh));
          // A successful component/body query can return a non-blocking touch.
          // The native return and mesh identity qualify the intersection.
          if(!meshIdentity||hit.add(216).readS32()!==meshIdentity.index||
             hit.add(220).readS32()!==meshIdentity.serial){rejectObstacle('component_identity_mismatch');return;}
          Memory.copy(output,params.add(traceProfile.component_hit),traceProfile.hit_size);
          // The weapon graph exits before combat on a touch. Classify the
          // verified mesh intersection as this owned bullet's blocking endpoint.
          // Keep all engine geometry/handles/bone and the original query buffer;
          // no world or actor collision settings are changed.
          const queryFlags=hit.add(traceProfile.combat.blocking_offset).readU8();
          output.add(traceProfile.combat.blocking_offset).writeU8(queryFlags|1);
          result.replace(1);shot.consumed=true;
          shot.contact={reference:hit.add(184).readS32(),serial:hit.add(188).readS32(),
            component:hit.add(216).readS32(),componentSerial:hit.add(220).readS32(),bone:hit.add(240).readU32(),
            flags:(queryFlags|1)&3,phase:stage.phase};
          obstacleTraceHits++;if(muzzle)obstacleMuzzleHits++;
          send({event:'obstacle_trace_applied',target_index:shot.entity.index,distance_m:norm(sub(location,start))/100,
            phase:stage.phase,query_contact_flags:queryFlags&3,contact_flags:shot.contact.flags,path:'owned_weapon_trace_to_real_target_mesh',original_trace_range_m:originalLength/100,component_query_range_m:norm(sub(end,start))/100,server_hit:'unverified'});
        }catch(e){rejectObstacle('query_error');send({event:'obstacle_trace_error',phase:'query',error:String(e)});}
      }
    });
    const install=()=>{
      const installed=[];
      try{for(const stage of stages)installed.push(installStage(stage));}
      catch(e){for(const hook of installed)hook.detach();throw e;}
      return{detach:()=>{for(const hook of installed)hook.detach();}};
    };
    obstacleTraceReady=true;
    syncObstacleTrace=()=>{
      const active=!failed&&!command?.stop&&command?.valid&&!command.menu_open&&
        command.config.silent&&command.config.through_obstacles&&hostAuthority(command);
      if(active&&!obstacleTraceHook)obstacleTraceHook=install();
      else if(!active&&obstacleTraceHook){obstacleTraceHook.detach();obstacleTraceHook=null;fireFrames.clear();}
    };
    syncObstacleTrace();
  }
}
send({event:'obstacle_trace_capability',ready:obstacleTraceReady,server_hit:'unverified',scope:'owned_GA_WeaponFire_camera_and_muzzle_traces'});


// Internal own-drone physics controller. Only scopes the original local Tick's
// native AddForce calls; collision and SmoothSync ownership/packets stay native.
const droneSpec=profile.drone_control,droneScopes=new Map();
let droneReady=false,droneFrames=0,droneForces=0,droneLastForce=0,droneDistance=0;
let droneReason='Автопилот выключен',droneStoppedId=0,droneFlight=null,droneNeutral=null;
function hasBytes(address,hex){for(let i=0;i<hex.length/2;i++)if(address.add(i).readU8()!==parseInt(hex.slice(i*2,i*2+2),16))return false;return true;}
function derives(actor,cls){
  let a=actor.add(16).readPointer();const seen=new Set();
  while(!a.isNull()&&!seen.has(a.toString())&&seen.size<64){
    if(a.equals(cls))return true;if(!liveIdentity(a))return false;seen.add(a.toString());a=a.add(0x40).readPointer();
  }return false;
}
function droneContext(){
  try {
  const c=command;
  if(!droneReady||failed||!c?.valid||c.stop||!c.drone||c.drone.id===droneStoppedId||c.drone.generation!==c.generation||
     !Number.isFinite(c.age_ms)||Date.now()-received+c.age_ms>150||c.menu_open||!foreground().equals(p(c.window)))return null;
  const d=c.local_drone,local=p(c.local),pc=p(c.pc);
  if(!d?.ready||!identity(c.local_identity)||!identity(d.body)||!identity(d.class)||!identity(d.world_settings)||
     !profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(c.world)))||
     !pc.add(field('Controller','Pawn')).readPointer().equals(local)||!local.add(field('Pawn','Controller')).readPointer().equals(pc)||
     !derives(local,p(d.class.address))||!local.add(field('Actor','RootComponent')).readPointer().equals(p(d.body.address))||
     !local.add(field('BP_Drone_Base_C','Body')).readPointer().equals(p(d.body.address))||
     !p(d.body.address).add(32).readPointer().equals(local)||local.add(field('BP_Drone_Base_C','bIsControlled')).readU8()===0||
     local.add(field('BP_Drone_Base_C','bIsBroken')).readU8()!==0||![2,3].includes(local.add(field('Actor','Role')).readU8()))return null;
  const ps=pc.add(field('Controller','PlayerState')).readPointer();
  if(!liveIdentity(ps)||!local.add(field('Pawn','PlayerState')).readPointer().equals(ps)||
     !ps.add(field('PlayerState','PawnPrivate')).readPointer().equals(local)||ps.add(field('BP_PlayerState_C','TeamID')).readS32()!==c.local_team)return null;
  const hs=local.add(field('FPVDrone','HealthSet')).readPointer(),hc=local.add(field('FPVDrone','HealthComponent')).readPointer();
  if(!liveIdentity(hs)||!liveIdentity(hc)||hc.add(field('FPVHealthComponent','DeathState')).readU8()!==0||!(hs.add(field('FPVHealthSet','Health')+12).readFloat()>0))return null;
  const target=c.drone.target;
  if(!identity(target)||target.address===c.local||target.team<0||target.team===c.local_team)return null;
  const actor=p(target.address),state=targetPlayerState(actor,target);
  if(!state||state.add(field('BP_PlayerState_C','TeamID')).readS32()!==target.team)return null;
  if(c.drone_allies?.length){
    const name=state.add(field('PlayerState','PlayerNamePrivate')),count=name.add(8).readS32(),capacity=name.add(12).readS32();
    if(count<1||count>129||capacity<count||capacity>1048576)return null;
    const text=name.readPointer().readUtf16String(count-1).trim().toLowerCase();
    if(c.drone_allies.some(n=>n.trim().toLowerCase()===text))return null;
  }
  const ths=actor.add(field('FPVCharacter','HealthSet')).readPointer(),thc=actor.add(field('FPVCharacter','HealthComponent')).readPointer();
  if(!liveIdentity(ths)||!liveIdentity(thc)||thc.add(field('FPVHealthComponent','DeathState')).readU8()!==0||!(ths.add(field('FPVHealthSet','Health')+12).readFloat()>0))return null;
  const level=p(c.world).add(field('World','PersistentLevel')).readPointer();
  if(!liveIdentity(level)||!level.add(32).readPointer().equals(p(c.world))||
     !level.add(field('Level','WorldSettings')).readPointer().equals(p(d.world_settings.address))||
     !p(d.world_settings.address).add(32).readPointer().equals(level))return null;
  return c;

  } catch (_) { return null; }
}
let droneNav={probes:0,blocked:0,initial_overlaps:0,last_component:null},dronePhysics=null;
function droneTarget(c){
  const actor=p(c.drone.target.address),vehicle=actor.add(field('BP_Character_Base_C','Vehicle')).readPointer();
  const owner=vehicle.isNull()?actor:vehicle,ownerId=liveIdentity(owner);
  if(!ownerId||!owner.add(32).readPointer().equals(actor.add(32).readPointer()))return null;
  const root=owner.add(field('Actor','RootComponent')).readPointer(),rootId=liveIdentity(root);
  if(!rootId||!root.add(32).readPointer().equals(owner))return null;
  let position=rd(root.add(0x200)),extent=null;
  if(!vehicle.isNull()){
    // Bounds are legal only on a real PrimitiveComponent, with the previously
    // pinned engine bounds ABI. A generic scene root is never read as a mesh.
    const primitive=fn('PrimitiveComponent.GetPhysicsLinearVelocity').add(32).readPointer();
    if(!droneGeometryReady||!liveIdentity(primitive)||!derives(root,primitive))return null;
    position=rd(root.add(profile.drone.component_bounds.origin_offset));
    extent=rd(root.add(profile.drone.component_bounds.extent_offset));
    if(!finite(extent)||extent.some(v=>v<=0||v>5000))return null;
  }
  let radius=1;
  if(extent)radius=Math.min(...extent);
  else {
    const capsule=actor.add(field('Character','CapsuleComponent')).readPointer(),capsuleId=liveIdentity(capsule);
    if(capsuleId&&capsule.add(32).readPointer().equals(actor)){
      const scale=rd(capsule.add(0x220)),value=capsule.add(field('CapsuleComponent','CapsuleRadius')).readFloat()*Math.max(Math.abs(scale[0]),Math.abs(scale[1]));
      if(Number.isFinite(value)&&value>=1&&value<=500&&identity(capsuleId))radius=value;
    }
  }
  const velocity=rd(root.add(field('SceneComponent','ComponentVelocity')));
  if(!finite(position)||!finite(velocity)||norm(velocity)>10000||!identity(ownerId)||!identity(rootId)||
     !actor.add(field('BP_Character_Base_C','Vehicle')).readPointer().equals(vehicle)||
     !owner.add(field('Actor','RootComponent')).readPointer().equals(root))return null;
  return {position,velocity,extent,radius,vehicle:vehicle.isNull()?null:ownerId,key:ownerId.index+':'+ownerId.serial+':'+rootId.index+':'+rootId.serial,
    source:vehicle.isNull()?'live_soldier_root':'qualified_vehicle_body_bounds'};
}
function droneIgnored(c,selected){
  const local=p(c.local),ignored=[local,p(c.drone.target.address)],pc=p(c.pc),state=pc.add(field('Controller','PlayerState')).readPointer();
  if(selected?.vehicle&&identity(selected.vehicle))ignored.push(p(selected.vehicle.address));
  const operator=pc.add(field('BP_PlayerController_C','Operator')).readPointer();
  if(liveIdentity(operator)&&!operator.equals(local)&&targetPlayerState(operator,{team_source:'BP_Character_Base_C.CurPlayerState'})?.equals(state))ignored.push(operator);
  const array=local.add(field('BP_Drone_Base_C','Ammos')),count=array.add(8).readS32(),capacity=array.add(12).readS32();
  if(count>=0&&count<=16&&capacity>=count&&capacity<=256){
    const data=array.readPointer();for(let i=0;i<count;i++){
      const actor=data.add(i*8).readPointer();
      if(liveIdentity(actor)&&actor.add(field('Actor','Owner')).readPointer().equals(local))ignored.push(actor);
    }
  }
  return ignored;
}
function visibilitySweep(c,start,end,extent,ignored,complex=false){
  const spec=droneSpec.navigation,name=spec.function,fields=spec.parameters,owner=fn(name).add(32).readPointer();
  if(!liveIdentity(owner))throw Error('drone_trace_owner_expired');
  const cdo=owner.add(droneSpec.class_default_object_offset).readPointer();
  if(cdo.isNull()||!cdo.add(16).readPointer().equals(owner)||!(cdo.add(8).readU32()&0x10)||(cdo.add(8).readU32()&0x18000))throw Error('drone_trace_cdo_invalid');
  const q=Memory.alloc(spec.size),list=Memory.alloc(ignored.length*8);
  q.add(fields.WorldContextObject).writePointer(p(c.local));wr(q.add(fields.Start),start);wr(q.add(fields.End),end);
  // These are measured world AABB extents: zero orientation is intentional.
  wr(q.add(fields.HalfSize),extent);q.add(fields.TraceChannel).writeU8(spec.trace_channel);
  q.add(fields.bTraceComplex).writeU8(complex?1:0);
  ignored.forEach((a,i)=>list.add(i*8).writePointer(a));q.add(fields.ActorsToIgnore).writePointer(list);
  q.add(fields.ActorsToIgnore+8).writeS32(ignored.length);q.add(fields.ActorsToIgnore+12).writeS32(ignored.length);q.add(fields.bIgnoreSelf).writeU8(1);
  event(cdo,name,q);
  return q.add(fields.ReturnValue).readU8()?q.add(fields.OutHit):null;
}
function droneTrace(c,start,end,extent,selected){
  const hit=visibilitySweep(c,start,end,extent,droneIgnored(c,selected));droneNav.probes++;
  const flags=hit?hit.add(173).readU8()&3:0;
  // Channel sweeps return blocking collision, unlike a broad all-object query.
  if(!(flags&1))return norm(sub(end,start));
  droneNav.blocked++;if(flags&2)droneNav.initial_overlaps++;
  droneNav.last_component={index:hit.add(216).readS32(),serial:hit.add(220).readS32(),flags};
  const distance=hit.add(droneSpec.hit_distance_offset).readFloat();
  const result={distance:Number.isFinite(distance)&&distance>=0?Math.min(norm(sub(end,start)),distance):0};
  const layout=droneSpec.navigation.contact_fields;
  if(layout){
    const normal=rd(hit.add(layout.Normal.offset)),depth=hit.add(layout.PenetrationDepth.offset).readFloat();
    const component=droneNav.last_component;
    // Only serial-qualified engine contact metadata can authorize a small
    // outward force. No coordinate correction or disabled collision is used.
    if(component.index>=0&&component.serial>0){
      const array=m.base.add(profile.object_array_rva),count=array.add(20).readS32();
      if(component.index<count){
        const chunk=array.readPointer().add(Math.floor(component.index/65536)*8).readPointer();
        const item=chunk.add((component.index%65536)*24),object=item.readPointer();
        if(item.add(16).readS32()===component.serial&&identity({address:object.toString(),...component}))
          Object.assign(result,{normal,depth,penetrating:!!(flags&2),component:component.index+':'+component.serial});
      }
    }
  }
  return result;
}
function droneBegin(actor){
  if(!command?.drone||!actor.equals(p(command.local)))return null;
  if(pressed(0x78)){droneStoppedId=command.drone.id;droneReason='Остановлен F9';return null;}
  const c=droneContext();if(!c){droneFlight=null;droneReason='Приостановлен: меню, фокус или изменившиеся данные';return null;}
  const d=c.local_drone,body=p(d.body.address),target=p(c.drone.target.address),root=target.add(field('Actor','RootComponent')).readPointer();
  if(!liveIdentity(root)||!root.add(32).readPointer().equals(target)||!body.readPointer().add(droneSpec.force_vtable_offset).readPointer().equals(m.base.add(droneSpec.force_rva)))return null;
  const selected=droneTarget(c);if(!selected){droneFlight=null;droneReason='Ожидание квалифицированной геометрии цели/транспорта';return null;}
  const position=rd(body.add(profile.drone.component_bounds.origin_offset)),targetPosition=selected.position;
  const extent=rd(body.add(profile.drone.component_bounds.extent_offset)),targetVelocity=selected.velocity;
  const q=Memory.alloc(32);event(body,'PrimitiveComponent.GetPhysicsLinearVelocity',q);const velocity=rd(q.add(8));
  if(!finite(position)||!finite(targetPosition)||!finite(velocity)||!finite(targetVelocity)||!finite(extent)||extent.some(v=>v<=0||v>5000)||norm(velocity)>100000)return null;
  const speed=Math.max(5,Math.min(200,c.drone.speed_mps))*100;
  if(!Number.isFinite(speed))return null;
  if(!droneFlight||droneFlight.id!==c.drone.id)droneFlight={id:c.drone.id,navigation:null};
  droneNav={probes:0,blocked:0,initial_overlaps:0,last_component:null};
  const begin=Date.now();
  const tracked=DroneGuidance.motion(droneFlight.motion,targetPosition,targetVelocity,begin,selected.key);
  if(tracked.reset)droneFlight.navigation=null;
  droneFlight.motion=tracked;
  const navigation=DroneGuidance.navigate(droneFlight.navigation,{position,velocity,target:targetPosition,
    targetVelocity:tracked.velocity,speed,now:begin,attack:true,targetRadius:selected.radius},
    (start,end,phase)=>{
      if(phase==='planning'&&Date.now()-begin>2){droneNav.budget_exhausted=true;return null;}
      return droneTrace(c,start,end,extent,selected);
    });
  droneFlight.navigation=navigation.state;
  const desired=navigation.desired;
  droneNav.mode=navigation.mode;droneNav.plans=navigation.state.plans;droneNav.approach_boost=navigation.boost;
  droneNav.search_nodes=navigation.searchNodes;droneNav.retries=navigation.retries;droneNav.deferred=navigation.deferred;
  droneNav.cache_hits=navigation.cacheHits;droneNav.intercept_seconds=navigation.interceptTime;
  droneNav.target_source=selected.source;droneNav.target_extent_cm=selected.extent;
  droneNav.planning_ms=Date.now()-begin;droneNav.waypoint_cm=navigation.waypoint;
  droneNav.clearance_cm=navigation.clearance;droneNav.momentum_clearance_cm=navigation.momentum;
  // WorldGravityZ is replicated; the lazy-computation flag is transient, not replicated.
  const gravityObject=p(d.world_settings.address);
  const gravity=gravityObject.add(field('WorldSettings','WorldGravityZ')).readFloat(),gq=Memory.alloc(1);
  event(body,'PrimitiveComponent.IsGravityEnabled',gq);
  if(!Number.isFinite(gravity)||gravity>0||gravity< -10000)return null;
  const accel=DroneGuidance.acceleration(velocity,desired,gq.readU8()?gravity:0,actor.add(field('BP_Drone_FPV_C','Linear  Damping')).readFloat(),true,navigation.boost);
  const rotation=[body.add(0x1e0).readDouble(),body.add(0x1e8).readDouble(),body.add(0x1f0).readDouble(),body.add(0x1f8).readDouble()];
  const attitude=DroneGuidance.attitude(rotation,navigation.direction,accel,droneFlight.attitude,Date.now());
  droneFlight.attitude=attitude.state;
  const angular=attitude.velocity;
  dronePhysics={position_cm:position,target_position_cm:targetPosition,velocity_cmps:velocity,target_velocity_cmps:targetVelocity,desired_velocity_cmps:desired,acceleration_cmps2:accel,body_extent_cm:extent,angular_velocity_degps:angular,attitude_target_degps:attitude.target,attitude_up:attitude.up,body_quaternion:rotation,navigation_mode:navigation.mode,target_point_source:selected.source,target_extent_cm:selected.extent,filtered_target_velocity_cmps:tracked.velocity};
  const scope={id:c.drone.id,generation:c.generation,body:d.body,owner:c.local_identity,world:c.world,pc:c.pc,accel,angular,calls:0,at:Date.now(),thread:Process.getCurrentThreadId()};
  droneScopes.set(scope.thread,scope);droneFrames++;droneDistance=navigation.distance/100;
  droneReason=({direct:'Наведение',detour:'Обход препятствия',braking:'Торможение перед препятствием',blocked:'Свободный путь не найден',unreachable:'Путь пока не найден: повторный поиск',planning:'Поиск прохода',escaping:'Выход из контакта'})[navigation.mode]+' · '+Math.round(droneDistance)+' м';
  return scope;
}
function droneEnd(scope,actor){
  if(scope){
    droneScopes.delete(scope.thread);
    const c=droneContext();
    if(c&&c.drone.id===scope.id&&c.generation===scope.generation&&scope.calls>0&&identity(scope.body)){
      const params=Memory.alloc(36);wr(params,scope.angular);event(p(scope.body.address),'PrimitiveComponent.SetPhysicsAngularVelocityInDegrees',params);
      droneNeutral=scope;
    }else if(scope.calls===0)droneReason='Штатная физика дрона не активна; воздействия нет';
  }
  if(!scope&&droneNeutral){
    const old=droneNeutral;droneNeutral=null;
    // Retire only own angular rate; never touch an unpossessed or reused object.
    if(actor.equals(p(old.owner.address))&&identity(old.owner)&&identity(old.body)&&
       profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(old.world)))&&
       p(old.pc).add(field('Controller','Pawn')).readPointer().equals(actor)&&actor.add(field('BP_Drone_Base_C','Body')).readPointer().equals(p(old.body.address))){
      const q=Memory.alloc(36);event(p(old.body.address),'PrimitiveComponent.SetPhysicsAngularVelocityInDegrees',q);
    }
  }
}
if(droneSpec){
  try{
    droneReady=droneSpec.qualified_functions.every(spec=>{
      const f=fn(spec.function);
      if(f.isNull()||!liveIdentity(f)||f.add(0xd8).readPointer().sub(m.base).toInt32()!==spec.exec_rva||
         f.add(0xb0).readU32()!==spec.flags||f.add(0xb4).readU8()!==spec.parms||f.add(0xb6).readU16()!==spec.size||
         f.add(0x68).readS32()!==spec.script_bytes||!hasBytes(m.base.add(spec.exec_rva),spec.prefix))return false;
      let prop=f.add(0x50).readPointer();const seen=new Set(),fields=[];
      while(!prop.isNull()&&!seen.has(prop.toString())&&seen.size<2048){
        seen.add(prop.toString());if(prop.add(0x38).readU32()&0x80)fields.push([prop.add(0x44).readS32(),prop.add(0x34).readS32()]);prop=prop.add(0x18).readPointer();
      }
      return spec.parameters.every(p=>fields.some(f=>f[0]===p.offset&&f[1]===p.size));
    })&&hasBytes(m.base.add(droneSpec.force_rva),droneSpec.force_prefix)&&hasBytes(m.base.add(droneSpec.force_thunk_call_rva),droneSpec.force_thunk_call_hex);
    if(droneReady)listeners.push(Interceptor.attach(m.base.add(droneSpec.force_rva),{
      onEnter(args){
        try{
        if(!this.returnAddress.equals(m.base.add(droneSpec.force_thunk_call_rva+6)))return;
        const scope=droneScopes.get(Process.getCurrentThreadId());if(!scope||!args[0].equals(p(scope.body.address)))return;
        const c=droneContext();if(!c||c.drone.id!==scope.id||c.generation!==scope.generation||!identity(scope.body)||Date.now()-scope.at>150)return;
        // This exact graph applies drag then thrust. Replace their total once,
        // using acceleration semantics; no position, velocity or collision writes.
        if(scope.calls>=2)throw Error('unexpected_drone_force_count');
        this.forceBuffer=Memory.alloc(24);wr(this.forceBuffer,scope.calls===0?scope.accel:[0,0,0]);args[1]=this.forceBuffer;args[3]=ptr(1);
        scope.calls++;droneForces++;droneLastForce=Date.now();
        }catch(e){reportError(e);}
      },
      onLeave(){this.forceBuffer=null;}
    }));
  }catch(e){droneReady=false;send({event:'drone_capability_rejected',reason:String(e)});}
}
send({event:'drone_capability',ready:droneReady,scope:'owned_original_physics_tick',network:'native_SmoothSync_unchanged'});

const apply = fn('GA_WeaponFire_C.ApplySpread'), tick = fn('BP_Character_Base_C.ReceiveTick');
if (apply.isNull() || tick.isNull()) throw new Error('qualified_script_functions_missing');
// FFrame Node +0x10, Locals +0x28 are verified in this exact image's ProcessInternal.
listeners.push(Interceptor.attach(m.base.add(profile.native.script_body_rva), {
  onEnter(args) {
    this.hit = false;
    try {
      this.fireFrame=null;this.obstacleCombat=null;this.rangeFrame=null;
      const node = args[1].add(0x10).readPointer();
      if(!combatFunction.isNull()&&node.equals(combatFunction)){this.obstacleCombat=enterObstacleCombat(args[1]);return;}
      if(!fireGraph.isNull()&&node.equals(fireGraph)){
        this.rangeFrame=beginShotRange(args[0]);this.fireFrame=enterFire(args[0]);
        return;
      }
      this.tickPawn=null;this.droneTick=null;this.droneScope=null;
      if(droneReady&&node.equals(fn('BP_Drone_FPV_C.ReceiveTick'))){this.droneTick=args[0];this.droneScope=droneBegin(args[0]);return;}
      if(node.equals(tick)){this.tickPawn=args[0];return;}
      if (!node.equals(apply)) return;
      shotCalls++;
      const pendingFire=currentFire();if(pendingFire)pendingFire.selection=null;
      const c = context();
      if (!c || !c.config.silent) {rejectShot('context_or_silent_inactive');return;}
      if(c.config.through_obstacles&&!hostAuthority(c)){rejectShot('server_authority_required_for_obstacles');return;}
      const ability = args[0], weapon = ability.add(0x5a0).readPointer();
      if (weapon.isNull()) {rejectShot('weapon_unavailable');return;}
      const weaponIdentity=liveIdentity(weapon);
      // OwnerAsPawn is unset on the inspected live AK-12 actors. The engine
      // Actor.Owner is the actual character and is checked again on return.
      if (!weaponIdentity || !weapon.add(field('Actor','Owner')).readPointer().equals(p(c.local))) {rejectShot('weapon_not_owned_by_local_soldier');return;}
      ownedShots++;
      const origin = rd(ability.add(0x6c8));
      if (!finite(origin) || args[2].isNull()) {rejectShot('shot_origin_or_result_invalid');return;}
      this.hit = true; this.ability = ability; this.weapon = weapon; this.weaponIdentity=weaponIdentity; this.result = args[2]; this.origin = origin; this.generation = c.generation;
    } catch (e) { reportError(e); }
  },
  onLeave() {
    if(this.droneTick){try{droneEnd(this.droneScope,this.droneTick);}catch(e){reportError(e);}return;}
    if(this.rangeFrame){try{endShotRange(this.rangeFrame);}catch(e){reportError(e);}return;}
    if(this.obstacleCombat){try{leaveObstacleCombat(this.obstacleCombat);}catch(e){reportError(e);}return;}
    if(this.fireFrame){leaveFire(this.fireFrame);return;}
    if(this.tickPawn){try{movementTick(this.tickPawn);survivalTick(this.tickPawn);}catch(e){reportError(e);}return;}
    if (!this.hit) return;
    try {
      const c = context();
      if (!c || !c.config.silent || c.generation !== this.generation || !identity(this.weaponIdentity) || !this.ability.add(0x5a0).readPointer().equals(this.weapon) || !this.weapon.add(field('Actor','Owner')).readPointer().equals(p(c.local))) {rejectShot('shot_context_changed');return;}
      const cm = p(c.camera_manager), cache = cm.add(field('PlayerCameraManager', 'CameraCachePrivate')), pov = cache.add(field('CameraCacheEntry', 'POV'));
      const camera = rd(pov.add(field('MinimalViewInfo', 'Rotation'))), pitch = camera[0] * Math.PI / 180, yaw = camera[1] * Math.PI / 180;
      const forward = [Math.cos(pitch) * Math.cos(yaw), Math.cos(pitch) * Math.sin(yaw), Math.sin(pitch)];
      const weaponRange=this.ability.add(0x490).readFloat()/100;lastWeaponRangeM=weaponRange;
      if(!Number.isFinite(weaponRange)||weaponRange<=0){rejectShot('weapon_range_unavailable');return;}
      let best = null;
      for (const e of c.targets) {
        if (!identity(e)) {rejectShot('target_identity');continue;}
        if (e.team < 0 || e.team === c.local_team || e.address === c.local) {rejectShot('target_relation');continue;}
        const entity = p(e.address), ps = targetPlayerState(entity,e);
        if (!ps || ps.add(field('BP_PlayerState_C', 'TeamID')).readS32() !== e.team) {rejectShot('target_player_state_changed');continue;}
        if(e.drone){
          const candidate=droneAim(c,e,ps);
          if(!candidate){rejectShot('drone_not_qualified');continue;}
          const point=candidate.point,delta=sub(point,this.origin),dist=norm(delta)/100,angle=Echo.math.angleDegrees(delta,forward);
          // Drone targeting uses the normal weapon hit/damage path and its real reach.
          if(dist>Math.max(1,Math.min(500,c.config.aim_distance))||dist>weaponRange){rejectShot('drone_weapon_range');continue;}
          if(angle>Math.max(1,Math.min(90,c.config.fov))/2){rejectShot('target_fov');continue;}
          const score=c.config.priority==='distance'?dist:c.config.priority==='health'?candidate.healthFraction:angle;
          if(!best||score<best.score||(score===best.score&&(angle<best.angle||(angle===best.angle&&(dist<best.dist||(dist===best.dist&&e.index<best.index))))))
            best={point,angle,dist,index:e.index,score,entity:e};
          continue;
        }
        const hc = entity.add(field('FPVCharacter', 'HealthComponent')).readPointer(), hs = entity.add(field('FPVCharacter', 'HealthSet')).readPointer();
        if (hc.isNull() || hs.isNull() || hc.add(field('FPVHealthComponent', 'DeathState')).readU8() !== 0) {rejectShot('target_dead_or_health');continue;}
        const health = hs.add(field('FPVHealthSet', 'Health') + 12).readFloat(); if (!Number.isFinite(health) || health <= 0) {rejectShot('target_dead_or_health');continue;}
        const mesh = entity.add(field('Character', 'Mesh')).readPointer();
        if (!mesh.equals(p(e.mesh)) || (!mesh.add(field('SkinnedMeshComponent', 'SkinnedAsset')).readPointer().equals(p(e.asset)) && !mesh.add(field('SkinnedMeshComponent', 'SkeletalMesh')).readPointer().equals(p(e.asset)))) {rejectShot('target_mesh_changed');continue;}
        const frame = mesh.add(field('SkeletalMeshComponent', 'LastPoseTickFrame')).readU32();
        if (Math.abs(frame - e.pose_frame) > 12 || Date.now() - received + e.pose_age_ms > 150) {rejectShot('target_pose_stale');continue;}
        const index = c.config.bone === 'head' ? e.head : e.chest;
        if (index < 0 || index >= e.bone_count) {rejectShot('target_bone_missing');continue;}
        const selector = mesh.add(0x638).readS32(); if (selector < 0 || selector > 1) {rejectShot('target_pose_array_invalid');continue;}
        const array = mesh.add(0x5f0 + selector * 16); if (array.add(8).readS32() !== e.bone_count) {rejectShot('target_pose_array_invalid');continue;}
        const localPoint = rd(array.readPointer().add(index * 96 + 32)), tr = mesh.add(0x1e0), q = [tr.readDouble(), tr.add(8).readDouble(), tr.add(16).readDouble(), tr.add(24).readDouble()], scale = rd(tr.add(64)), translation = rd(tr.add(32));
        const v = localPoint.map((x, i) => x * scale[i]);
        const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
        const u = cross(q, v).map(x => x * 2), uu = cross(q, u), point = v.map((x, i) => x + u[i] * q[3] + uu[i] + translation[i]);
        if (!finite(point) || !finite(q) || Math.abs(norm(q) - 1) > .01 || !finite(scale) || scale.some(x => x <= 0 || x >= 100) || !finite(translation) || mesh.add(0x638).readS32() !== selector || !identity(e)) {rejectShot('target_transform_invalid');continue;}
        const delta = sub(point, this.origin), dist = norm(delta) / 100;
        if (dist > Math.max(1, Math.min(500, c.config.aim_distance))) {rejectShot('target_distance');continue;}
        if(!c.config.through_obstacles&&dist>weaponRange){rejectShot('weapon_trace_range');continue;}
        const angle=Echo.math.angleDegrees(delta,forward);
        if (angle > Math.max(1, Math.min(90, c.config.fov)) / 2) {rejectShot('target_fov');continue;}
        const maxHealth=hs.add(field('FPVHealthSet','MaxHealth')+12).readFloat();
        const healthFraction=Number.isFinite(maxHealth)&&maxHealth>0?Math.max(0,Math.min(1,health/maxHealth)):2;
        const score=c.config.priority==='distance'?dist:c.config.priority==='health'?healthFraction:angle;
        // Aeris total order: primary score, screen error, distance, stable ID.
        if (!best||score<best.score||(score===best.score&&(angle<best.angle||(angle===best.angle&&(dist<best.dist||(dist===best.dist&&e.index<best.index))))))best={point,angle,dist,index:e.index,score,entity:e};
      }
      if (!best) {rejectShot('no_eligible_target'); send({event: 'shot_unchanged', reason: 'no_eligible_target', candidate_count:c.targets.length}); return; }
      const delta = sub(best.point, this.origin);
      wr(this.result, [deg(Math.atan2(delta[2], Math.hypot(delta[0], delta[1]))), deg(Math.atan2(delta[1], delta[0])), 0]);
      const range=rangeScopeFor(this.ability);
      if(range){
        const healthSet=p(best.entity.address).add(field(best.entity.drone?'FPVDrone':'FPVCharacter','HealthSet')).readPointer();
        range.selection={entity:best.entity,distance_m:best.dist,healthIdentity:liveIdentity(healthSet),
          before:healthSet.isNull()?NaN:healthSet.add(field('FPVHealthSet','Health')+12).readFloat()};
      }
      const fire=currentFire();
      if(fire&&fire.ability.equals(this.ability)&&c.config.through_obstacles&&!best.entity.drone){
        const healthSet=p(best.entity.address).add(field('FPVCharacter','HealthSet')).readPointer();
        fire.selection={entity:best.entity,point:best.point,at:Date.now(),consumed:false,healthSet,
          healthIdentity:liveIdentity(healthSet),healthBefore:healthSet.isNull()?null:healthSet.add(field('FPVHealthSet','Health')+12).readFloat()};
      }
      redirects++;if(best.entity.drone)droneRedirects++;
      send({event: 'shot_direction_redirected', native_weapon_range_m:range?range.before/100:weaponRange, scoped_range:!!range, target_index: best.index, target_kind:best.entity.drone?'drone':'soldier', angle_degrees: best.angle, distance_m: best.dist, weapon_trace_range_m: this.ability.add(0x490).readFloat() / 100, server_hit: 'unverified'});
    } catch (e) { reportError(e); }
  }
}));
setInterval(() => {
  const now = Date.now();
  try{observeRangeHealth();}catch(_){rangeHealth.clear();}
  if (now - lastReport >= 1000) { lastReport = now; send({event: 'agent_status', drone_ready:droneReady,drone_active:Date.now()-droneLastForce<200,drone_frames:droneFrames,drone_forces:droneForces,drone_distance_m:droneDistance,drone_reason:droneReason,drone_navigation:droneNav,drone_physics:dronePhysics, range_ready:!!shotRangeContract,range_applied:rangeApplied,range_restored:rangeRestored,range_active:rangeScopes.size,range_engine_traces:rangeTraceCalls,drone_geometry_ready:droneGeometryReady,drone_redirects:droneRedirects,ticks, speedCalls, modifiedSpeedCalls, last_base_speed_mps:lastBaseSpeed, last_effective_speed_mps:lastEffectiveSpeed, last_input:lastInput, redirects, shot_calls:shotCalls,owned_shots:ownedShots,shot_rejections:shotRejects,obstacle_trace_ready:obstacleTraceReady,obstacle_trace_active:!!obstacleTraceHook,obstacle_trace_observed:obstacleTraceObserved,obstacle_trace_calls:obstacleTraceCalls,obstacle_trace_hits:obstacleTraceHits,obstacle_muzzle_hits:obstacleMuzzleHits,obstacle_combat_calls:obstacleCombatCalls,last_weapon_trace_range_m:lastWeaponRangeM,obstacle_trace_rejections:obstacleRejects,god_active:!!god,god_blocked:godBlocked,god_reason:godReason,ammo_active:ammoActive,ammo_ready:ammoHookReady,ammo_reason:ammoReason,ammo_prevented:ammoPrevented,ammo_magazine:ammoMagazine,ammo_capacity:ammoCapacity,flight_active: !!flight, flight_blocked: flightBlocked, command_fresh: now - received <= 200}); }
  // Restoration itself only runs on a qualified game-thread tick.
  // A pawn destroyed/unpossessed during a map transition may never tick again.
  // Discard only the expired bookkeeping here; do not call game APIs or write it.
  if(command?.stop&&flight){
    try{
      const old=flight;
      if(!profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(old.world)))||
         !identity(old.identity)||
         !p(old.pc).add(field('Controller','Pawn')).readPointer().equals(p(old.identity.address))){
        flight=null;send({event:'fly_restore_abandoned',reason:'expired_owner_during_detach'});
      }
    }catch(e){reportError(e);}
  }
  if(command?.stop&&god){
    try{
      if(!profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(god.world)))||
         !identity(god.owner)||!identity(god.asc)){
        god=null;send({event:'god_restore_abandoned',reason:'expired_owner_during_detach'});
      }
    }catch(e){reportError(e);}
  }
  if(command?.stop&&droneNeutral){
    try{const old=droneNeutral;
      if(!identity(old.owner)||!identity(old.body)||!profile.world_rvas.some(rva=>m.base.add(rva).readPointer().equals(p(old.world)))||
         !p(old.pc).add(field('Controller','Pawn')).readPointer().equals(p(old.owner.address)))droneNeutral=null;
    }catch(_){droneNeutral=null;}
  }
  if (command && command.stop && !flight && !god && !rangeScopes.size && !droneScopes.size && !droneNeutral && !stopped) { stopped = true; send({event: 'safe_to_detach'}); }
}, 100);
send({event: 'agent_ready', implementation: 'exact-build-script-return-and-movement-hooks',movement_observers:installedMovementObservers});
