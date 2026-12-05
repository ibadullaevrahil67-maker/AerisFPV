'use strict';
const fs=require('fs'),vm=require('vm'),assert=require('assert'),G=require('../agent/drone_guidance');
let checks=0;const check=(v,s)=>{checks++;assert(v,s);};
const near=(a,b,e=1e-7)=>Math.abs(a-b)<e;
check(G.pursuit([0,0,0],[0,0,0],[10000,0,5000],[0,0,0],2000).direction[2]>0,'true three-dimensional climb');
check(G.pursuit([0,0,0],[0,0,0],[10000,0,0],[0,500,0],2000).direction[1]>0,'lead moving player');
check(G.acceleration([0,0,0],[0,0,0],-980,0)[2]===980,'hover compensates actual world gravity');
check(G.acceleration([2000,0,0],[0,0,0],-980,0)[0]<0,'brakes existing physical momentum');
check(G.norm(G.acceleration([0,0,0],[50000,0,0],-980,0))<=4000,'bounded acceleration');
check(G.route([1,0,0],[100,2000,2000,2000],2000,null).index!==0,'blocked forward ray selects real clear fan');
check(G.route([1,0,0],[0,0,0,0,0,0,0,0],2000,null)===null,'no clear path brakes rather than claiming a route');
check(G.angular([0,0,0,1],[-1,0,0],[0,0,980])[2]>0,'exact opposite heading initiates turn');
assert.throws(()=>G.angular([0,0,0,2],[1,0,0],[0,0,1]));checks++;
// Numerical closed-loop simulation checks controller stability at different dt;
// this is not UE gameplay, collision or server acceptance evidence.
for(const hz of [30,60,120]){
 let pos=[0,0,1500],vel=[0,0,0],closest=Infinity;
 for(let n=0;n<hz*15;n++){
  const target=[10000,200*n/hz,5000],desired=G.pursuit(pos,vel,target,[0,200,0],2000).velocity;
  const force=G.acceleration(vel,desired,-980,.1);vel=G.add(vel,G.mul(G.add(force,[0,0,-980]),1/hz));vel=G.mul(vel,Math.max(0,1-.1/hz));pos=G.add(pos,G.mul(vel,1/hz));
  closest=Math.min(closest,G.norm(G.sub(target,pos)));check([...pos,...vel].every(Number.isFinite),'finite closed-loop simulation');
 }
 check(closest<100,'physical guidance intercepts moving target within one metre in numerical fixture');
}
function fixture({badPrefix=false,traceCost=0,physicsVelocity=[0,0,0]}={}){
 const profile=JSON.parse(fs.readFileSync('profiles/23452483.json','utf8')),mem=new Map(),hooks=new Map(),messages=[],forces=[],angles=[],keys=new Set();
 const unreadable=new Set(), mouse=[];
 let componentFixture=null, worldTrace=null;
 let allocation=0x10000000,receive,interval,now=10000,traceBlocked=false,traceTouchOnly=false;const traceShapes=[],ignoreLists=[];
 class P{
  constructor(v){this.n=Number(v?.n??v??0);}add(v){return new P(this.n+v);}sub(v){return new P(this.n-Number(v?.n??v));}equals(v){return this.n===v.n;}compare(v){return Math.sign(this.n-v.n);}isNull(){return !this.n;}toInt32(){return this.n|0;}toString(){return '0x'+this.n.toString(16);}
  readUtf16String(){return mem.get(this.n)||'';}readPointer(){if(unreadable.has(this.n))throw Error("access violation fixture");return new P(mem.get(this.n)||0);}readS32(){if(unreadable.has(this.n))throw Error("access violation fixture");return mem.get(this.n)||0;}readU32(){return this.readS32();}readU16(){return this.readS32();}readU8(){return this.readS32();}readDouble(){return this.readS32();}readFloat(){return this.readS32();}
  writePointer(v){mem.set(this.n,v.n);}writeS32(v){mem.set(this.n,v);}writeU32(v){mem.set(this.n,v);}writeU8(v){mem.set(this.n,v);}writeDouble(v){mem.set(this.n,v);}writeFloat(v){mem.set(this.n,v);}
 }
 const ptr=v=>new P(v),set=(a,v)=>mem.set(a,v),off=(t,n)=>profile.types[t].fields[n].offset,vec=(a,v)=>v.forEach((n,i)=>set(a+i*8,n));
 const base=0x100000,local=0x200000,body=0x210000,cls=0x220000,pc=0x230000,world=0x240000,ps=0x250000,hs=0x260000,hc=0x270000,enemy=0x280000,eps=0x290000,ehs=0x2a0000,ehc=0x2b0000,root=0x2c0000,level=0x2d0000,settings=0x2e0000,vt=0x2f0000;
 let index=0;const identity=a=>{const i=++index;set(a+12,i);set(base+profile.object_array_rva,0x300000);set(base+profile.object_array_rva+20,100);set(0x300000,0x310000);set(0x310000+i*24,a);set(0x310000+i*24+16,i+100);return{address:ptr(a).toString(),index:i,serial:i+100};};
 const localId=identity(local),bodyId=identity(body),classId=identity(cls),settingsId=identity(settings);[pc,world,ps,hs,hc,eps,ehs,ehc,root,level].forEach(identity);const target=identity(enemy);
 const field=(a,t,n,v)=>set(a+off(t,n),v);
 profile.world_rvas.forEach(r=>set(base+r,world));field(pc,'Controller','Pawn',local);field(pc,'Controller','PlayerState',ps);field(local,'Pawn','Controller',pc);field(local,'Pawn','PlayerState',ps);field(ps,'PlayerState','PawnPrivate',local);field(ps,'BP_PlayerState_C','TeamID',0);
 field(local,'BP_Drone_Base_C','Body',body);field(local,'BP_Drone_Base_C','bIsControlled',1);field(local,'Actor','RootComponent',body);field(local,'Actor','Role',2);set(local+16,cls);set(body+32,local);set(body,vt);set(vt+profile.drone_control.force_vtable_offset,base+profile.drone_control.force_rva);set(vt+profile.native.process_event_slot_bytes,base+0x6000);
 field(local,'FPVDrone','HealthSet',hs);field(local,'FPVDrone','HealthComponent',hc);set(hs+off('FPVHealthSet','Health')+12,100);set(ehs+off('FPVHealthSet','Health')+12,100);
 field(enemy,'Pawn','PlayerState',eps);field(eps,'BP_PlayerState_C','TeamID',1);field(enemy,'FPVCharacter','HealthSet',ehs);field(enemy,'FPVCharacter','HealthComponent',ehc);field(enemy,'Actor','RootComponent',root);set(root+32,enemy);
 field(world,'World','PersistentLevel',level);set(level+32,world);field(level,'Level','WorldSettings',settings);set(settings+32,level);field(settings,'WorldSettings','WorldGravityZ',-980);field(settings,'WorldSettings','bWorldGravitySet',1);
 vec(body+264,[0,0,1000]);vec(body+288,[17,17,12]);vec(root+0x200,[10000,0,1000]);vec(body+0x1e0,[0,0,0]);set(body+0x1f8,1);
 const functions={'GA_WeaponFire_C.ApplySpread':'0x700000','BP_Character_Base_C.ReceiveTick':'0x710000','PrimitiveComponent.K2_LineTraceComponent':'0x715000'};
 const fireGraph=0x716000,rangeOwner=0x717000,rangeScript=0x718000,rangeProperty=0x719000;
 functions['GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire']=ptr(fireGraph).toString();
 identity(rangeOwner);
 set(fireGraph+32,rangeOwner);set(fireGraph+0x60,rangeScript);
 set(fireGraph+0x68,profile.shot_range.graph_bytes);set(fireGraph+0xb0,profile.shot_range.graph_flags);
 set(rangeOwner+0x50,rangeProperty);set(rangeProperty+0x44,off('GA_WeaponFire_C','TraceMaxDistance'));set(rangeProperty+0x34,4);
 for(const at of profile.shot_range.field_references)set(rangeScript+at,rangeProperty);
 profile.drone_control.qualified_functions.forEach((spec,i)=>{
  const a=0x720000+i*0x10000;functions[spec.function]=ptr(a).toString();identity(a);set(a+0xd8,base+spec.exec_rva);set(a+0xb0,spec.flags);set(a+0xb4,spec.parms);set(a+0xb6,spec.size);set(a+0x68,spec.script_bytes);
  for(let n=0;n<spec.prefix.length/2;n++)set(base+spec.exec_rva+n,parseInt(spec.prefix.slice(n*2,n*2+2),16));
  let first=0,prev=0;for(const f of spec.parameters){allocation+=256;const prop=allocation;if(!first)first=prop;if(prev)set(prev+0x18,prop);set(prop+0x38,0x80);set(prop+0x44,f.offset);set(prop+0x34,f.size);prev=prop;}set(a+0x50,first);
 });
 for(const [a,hex] of [[base+profile.drone_control.force_rva,profile.drone_control.force_prefix],[base+profile.drone_control.force_thunk_call_rva,profile.drone_control.force_thunk_call_hex]])for(let i=0;i<hex.length/2;i++)set(a+i,parseInt(hex.slice(i*2,i*2+2),16));
 if(badPrefix)set(base+profile.drone_control.force_rva,0);
 const library=0x900000,cdo=0x910000;identity(library);set(Number(functions['KismetSystemLibrary.BoxTraceSingle'])+32,library);set(library+272,cdo);set(cdo+16,library);set(cdo+8,0x10);set(cdo,vt);
 const command={valid:true,age_ms:0,world:ptr(world).toString(),pc:ptr(pc).toString(),local:ptr(local).toString(),local_team:0,local_identity:localId,window:'0x999',generation:2,menu_open:false,config:{},targets:[],local_drone:{ready:true,body:bodyId,class:classId,world_settings:settingsId},drone:{id:1,generation:2,target:{...target,player_state:ptr(eps).toString(),team:1},speed_mps:20}};
 const boundsSpec=profile.drone.component_bounds;
 for(let i=0;i<boundsSpec.code_hex.length/2;i++)set(base+boundsSpec.code_rva+i,parseInt(boundsSpec.code_hex.slice(i*2,i*2+2),16));
 const primitiveClass=0x920000;identity(primitiveClass);set(Number(functions['PrimitiveComponent.GetPhysicsLinearVelocity'])+32,primitiveClass);
 function NativeFunction(a){
  if(a.n===1)return key=>keys.has(key)?0x8000:0;if(a.n===2)return()=>ptr(0x999);if(a.n===3)return flag=>mouse.push(flag);if(a.n===base+profile.native.get_max_speed_rva)return()=>600;
  if(a.n===base+0x6000)return(object,f,q)=>{
   if(f.toString()===functions['PrimitiveComponent.GetPhysicsLinearVelocity'])vec(q.n+8,physicsVelocity);
   else if(f.toString()===functions['PrimitiveComponent.IsGravityEnabled'])q.writeU8(1);
   else if(f.toString()===functions['PrimitiveComponent.SetPhysicsAngularVelocityInDegrees'])angles.push([q.readDouble(),q.add(8).readDouble(),q.add(16).readDouble()]);
   else if(f.toString()===functions['KismetSystemLibrary.BoxTraceSingle']){
    now+=traceCost;traceShapes.push([q.add(56).readDouble(),q.add(64).readDouble(),q.add(72).readDouble()]);const n=q.add(120).readS32(),a=q.add(112).readPointer();ignoreLists.push(Array.from({length:n},(_,i)=>a.add(i*8).readPointer().n));
    const blocked=worldTrace?worldTrace(q):traceBlocked;
    q.add(432).writeU8(blocked||traceTouchOnly?1:0);q.add(136+173).writeU8(blocked?3:0);q.add(136+8).writeFloat(0);
   }
   else if(f.toString()===functions['PrimitiveComponent.K2_LineTraceComponent']&&componentFixture){
    const spec=profile.obstacle_trace,hit=q.add(spec.component_hit);
    const point=componentFixture.point;
    vec(q.n+spec.component_location,point);
    hit.add(216).writeS32(componentFixture.mesh.index);
    hit.add(220).writeS32(componentFixture.mesh.serial);
    hit.add(spec.combat.bone_offset).writeU32(componentFixture.bone?.[0]??0);
    hit.add(spec.combat.bone_offset+4).writeU32(componentFixture.bone?.[1]??0);
    q.add(spec.component_return).writeU8(1);
   }
  };throw Error('unexpected native '+a);
 }
 const sandbox={profile,options:{base:ptr(base).toString(),functions,command},ptr,Process:{getCurrentThreadId:()=>1,getModuleByName:n=>n==='user32.dll'?{getExportByName:n=>ptr(n==='GetAsyncKeyState'?1:n==='mouse_event'?3:2)}:{base:ptr(base),size:0xb000000}},NativeFunction,NativeCallback:function(fn){return fn;},Memory:{alloc:()=>ptr(allocation+=4096)},Interceptor:{attach:(a,cb)=>{hooks.set(a.n,cb);return{detach:()=>hooks.delete(a.n)};},replace:()=>{}},recv:(t,cb)=>receive=cb,send:m=>messages.push(m),setInterval:cb=>interval=cb,setTimeout:()=>{},Date:{now:()=>now},console};
 vm.createContext(sandbox);vm.runInContext('const Echo={};\n'+fs.readFileSync('aeris/agent/03_math.js','utf8')+'\n'+fs.readFileSync('agent/drone_guidance.js','utf8')+'\n'+fs.readFileSync('agent/runtime.js','utf8'),sandbox);
 const update=()=>receive({payload:command});
 function force(a=body){const original=ptr(allocation+=4096);vec(original.n,[7,8,9]);const args=[ptr(a),original,ptr(0),ptr(0)];hooks.get(base+profile.drone_control.force_rva)?.onEnter.call({returnAddress:ptr(base+profile.drone_control.force_thunk_call_rva+6)},args);forces.push({changed:args[1]!==original,accel:args[3].n,vector:[args[1].readDouble(),args[1].add(8).readDouble(),args[1].add(16).readDouble()]});return forces.at(-1);}
 function tick({other=false,inside}={}){const frame=ptr(allocation+=4096);set(frame.n+0x10,Number(functions['BP_Drone_FPV_C.ReceiveTick']));const cb=hooks.get(base+profile.native.script_body_rva),state={};cb.onEnter.call(state,[ptr(other?enemy:local),frame,ptr(0)]);if(inside)inside();else{force();force();}cb.onLeave.call(state);now+=17;update();}
 const weaponCall=(ability,node)=>{const frame=ptr(allocation+=4096),out=ptr(allocation+=4096),cb=hooks.get(base+profile.native.script_body_rva),state={};
  set(frame.n+0x10,node);cb.onEnter.call(state,[ptr(ability),frame,out]);cb.onLeave.call(state);return out.add(8).readDouble();};
 const spread=ability=>weaponCall(ability,Number(functions['GA_WeaponFire_C.ApplySpread']));
 return{command,mem,set,vec,primitiveClass,root,enemy,target,unreadable,identity,traceShapes,ignoreLists,field,body,local,pc,ps,eps,ehs,hs,hc,vt,profile,messages,forces,angles,keys,tick,force,spread,mouse,update,rangeOwner,fire:ability=>weaponCall(ability,fireGraph),
  setComponent:v=>componentFixture=v,setWorldTrace:v=>worldTrace=v,advance:n=>now+=n,block:()=>{traceBlocked=true;},touchOnly:()=>{traceTouchOnly=true;},eval:s=>vm.runInContext(s,sandbox)};
}
let f=fixture();check(f.messages.some(m=>m.event==='drone_capability'&&m.ready),'exact contract qualifies in isolated memory model');
f.field(0x2e0000,'WorldSettings','bWorldGravitySet',0);
f.tick();check(f.forces[0].changed&&f.forces[0].accel===1&&f.forces[0].vector[0]>0&&f.forces[0].vector[2]===980,'actual agent scopes real force toward chosen target with gravity compensation');
check(f.forces[1].changed&&f.forces[1].vector.every(v=>v===0),'two native drag/thrust forces replaced with one total acceleration');
check(f.angles.length===1,'actual agent controls physics angular rate on original game tick');
check(f.traceShapes.length>0&&f.traceShapes.every(v=>v.join(',')==='17,17,12'),'navigation sweeps measured box extents rather than an oversized bounding sphere');
check(!f.force().changed,'same own body outside original Tick is never changed');
f.tick({other:true});check(!f.forces.at(-1).changed,'other drone Tick cannot acquire local scope');
const reject=(change,label)=>{const q=fixture();change(q);q.update();q.tick();check(q.forces.every(v=>!v.changed),label);};
reject(q=>q.command.menu_open=true,'menu blocks new forces');
reject(q=>q.field(q.pc,'Controller','Pawn',0),'possession loss blocks forces');
reject(q=>q.field(q.local,'BP_Drone_Base_C','bIsBroken',1),'broken own drone blocks forces');
reject(q=>q.field(q.eps,'BP_PlayerState_C','TeamID',0),'new allied target blocks forces');
reject(q=>q.set(q.ehs+q.profile.types.FPVHealthSet.fields.Health.offset+12,0),'dead target blocks forces');
reject(q=>q.command.local_drone.body.serial++,'reused body identity blocks forces');
reject(q=>q.command.age_ms=1000,'stale acquisition blocks forces');
reject(q=>q.command.drone.generation++,'old match generation blocks forces');
reject(q=>q.keys.add(0x78),'F9 cancels current request internally');
reject(q=>q.command.stop=true,'detach command stops force changes');
f=fixture({badPrefix:true});f.tick();check(f.forces.every(v=>!v.changed),'changed native ABI prevents capability installation');
f=fixture();f.tick({inside:()=>{const a=f.force(0xdead);check(!a.changed,'foreign body untouched inside own Tick');f.force();f.force();}});
f=fixture();f.touchOnly();f.tick();check(f.forces[0].vector[0]>0,'non-blocking sensor contact cannot make an empty corridor hover');
f=fixture();const ownOperator=0x980000;f.identity(ownOperator);f.field(f.pc,'BP_PlayerController_C','Operator',ownOperator);f.field(ownOperator,'BP_Character_Base_C','CurPlayerState',f.ps);f.tick();check(f.ignoreLists[0].includes(ownOperator),'own qualified operator is ignored only by navigation sweeps');
f=fixture();const foreignOperator=0x980000;f.identity(foreignOperator);f.field(f.pc,'BP_PlayerController_C','Operator',foreignOperator);f.field(foreignOperator,'Pawn','PlayerState',f.eps);f.tick();check(!f.ignoreLists[0].includes(foreignOperator),'foreign player is not trusted as the own operator');
f=fixture();f.block();f.tick();check(near(f.forces[0].vector[0],0)&&near(f.forces[0].vector[2],980),'closed obstacle fan holds/brakes rather than flying through world geometry');
f=fixture();f.tick();f.command.drone=null;f.update();f.tick();check(f.angles.at(-1).every(v=>v===0),'stop retires own angular command on next qualified tick');
check(!f.messages.some(m=>m.event==='agent_error'),'new controller has no swallowed model exception');
f=fixture();f.tick();f.block();f.tick();check(f.forces[2].vector[0]<=0,'new obstacle brakes on next physics tick instead of cached clearance');
f=fixture();f.keys.add(0x78);f.tick();f.keys.clear();f.tick();check(f.forces.every(v=>!v.changed),'F9 remains cancelled after key release');
f.command.drone.id=2;f.update();f.tick();check(f.forces.at(-2).changed,'explicit new request can restart after F9');
reject(q=>q.set(0x2c0000+32,q.local),'target root belonging to another actor is rejected');
f=fixture();f.tick();f.command.menu_open=true;f.update();f.tick();f.command.menu_open=false;f.update();f.block();f.tick();check(f.forces.at(-2).vector[0]<=0,'menu pause resumes with new obstacle data');
// Object destruction between host acquisition and game Tick is data loss, not a
// permanent agent failure. It must reject the Tick and recover on fresh data.
f=fixture();f.unreadable.add(f.local+12);f.tick();
check(f.forces.every(v=>!v.changed),'unreadable own identity acquired physics scope');
check(!f.messages.some(m=>m.event==='agent_error'),'destroyed identity killed every feature');
f.unreadable.clear();f.tick();check(f.forces.at(-2).changed,'fresh identity could not recover after rejected Tick');
f=fixture();f.unreadable.add(f.pc+f.profile.types.Controller.fields.Pawn.offset);f.tick();
check(!f.messages.some(m=>m.event==='agent_error')&&f.forces.every(v=>!v.changed),'possession race killed agent instead of suspending');
f.unreadable.clear();f.tick();check(f.forces.at(-2).changed,'possession qualification never resumed');
console.log(checks+' drone guidance/control checks passed (isolated physics model; not gameplay acceptance)');

const vehicleFixture=fixture(),vehicle=0xa00000,vehicleBody=0xa10000;
vehicleFixture.identity(vehicle);vehicleFixture.identity(vehicleBody);
vehicleFixture.field(vehicleFixture.enemy,'BP_Character_Base_C','Vehicle',vehicle);
vehicleFixture.field(vehicle,'Actor','RootComponent',vehicleBody);
vehicleFixture.set(vehicleBody+32,vehicle);vehicleFixture.set(vehicleBody+16,vehicleFixture.primitiveClass);
vehicleFixture.vec(vehicleBody+264,[8000,0,1100]);vehicleFixture.vec(vehicleBody+288,[200,95,80]);
vehicleFixture.vec(vehicleBody+vehicleFixture.profile.types.SceneComponent.fields.ComponentVelocity.offset,[700,0,0]);
vehicleFixture.vec(vehicleFixture.root+0x200,[8000,0,9000]); // Seat is deliberately inconsistent.
vehicleFixture.tick();
check(vehicleFixture.forces[0].changed,'qualified vehicle body starts attack');
check(vehicleFixture.ignoreLists.every(row=>row.includes(vehicle)),'selected vehicle cannot block its own attack sweeps');
check(vehicleFixture.eval("dronePhysics.target_point_source")==='qualified_vehicle_body_bounds','actual runtime uses car body instead of unstable soldier root');
check(vehicleFixture.eval("dronePhysics.target_position_cm[2]")===1100,'car target height ignores seat oscillation');
vehicleFixture.set(vehicleBody+32,0);vehicleFixture.tick();
check(!vehicleFixture.forces.at(-1).changed,'vehicle body ownership loss suspends forces');
const excludedFixture=fixture();excludedFixture.command.drone_allies=['Alice'];excludedFixture.update();excludedFixture.tick();
check(!excludedFixture.forces.at(-1).changed,'invalid live name cannot bypass populated ally list');
console.log(checks+' total drone checks including vehicle ownership and allies');

const named=fixture(),nameField=named.eps+named.profile.types.PlayerState.fields.PlayerNamePrivate.offset;
named.set(nameField,0xb00000);named.set(nameField+8,6);named.set(nameField+12,6);named.set(0xb00000,'Alice');
named.command.drone_allies=[' aLiCe '];named.update();named.tick();
check(!named.forces.at(-1).changed,'live Tick rechecks a named ally before applying force');
named.command.drone_allies=['Bob'];named.update();named.tick();
check(named.forces.at(-1).changed,'unrelated ally entry does not block enemy target');
console.log(checks+' final drone checks');

// Slow native queries must not consume the validation budget and cause a hover.
const slow=fixture({traceCost:4});
for(let tick=0;tick<10;tick++){
 slow.tick();
 check(slow.forces.at(-2).changed&&slow.forces.at(-2).vector[0]>0,'slow clear traces caused an artificial pause');
 check(slow.eval("droneNav.probes")<=30,'slow traces exceeded bounded native calls');
}
const fast=fixture({physicsVelocity:[9000,0,0]});fast.command.drone.speed_mps=100;fast.update();fast.tick();
check(fast.forces.at(-2).changed&&fast.forces.at(-2).vector[0]>0,'100 m/s request still clamped to legacy 40 m/s');
const faster=fixture({physicsVelocity:[19000,0,0]});faster.command.drone.speed_mps=200;faster.update();faster.tick();
check(faster.forces.at(-2).changed&&faster.forces.at(-2).vector[0]>0,'200 m/s request still clamped to 100 m/s');
check(G.norm(G.acceleration([0,0,0],[10000,0,0],-980,.1,true))<=24000,'attack force bound');
console.log(checks+' final drone checks including slow native traces and high speed');

// An obsolete controller/configuration cannot restore the removed automatic fire.
const obsolete=fixture();
obsolete.command.config={trigger:true,trigger_delay_ms:0};
obsolete.command.trigger_targets=[{...obsolete.target,team:1}];
for(const menu of [false,true]){
 obsolete.command.menu_open=menu;obsolete.update();
 for(let n=0;n<20;n++){obsolete.tick();obsolete.advance(60);}
 check(obsolete.mouse.length===0,'legacy configuration never generates mouse input');
}
check(obsolete.eval('typeof triggerTick')==='undefined','automatic fire implementation removed');
console.log(checks+' final drone checks with legacy automatic-fire input ignored');
