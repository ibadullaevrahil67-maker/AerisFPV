'use strict';
// Execute the shipped agent against isolated effect/inventory API contracts.
// These checks do not establish native immunity or real gameplay effects.
const fs=require('fs'),vm=require('vm'),assert=require('assert');
const profile=JSON.parse(fs.readFileSync('profiles/23452483.json','utf8'));
let checks=0;function check(v,n){checks++;assert(v,n);}
function fixture({badSite=false}={}){
 const mem=new Map(),hooks=new Map(),messages=[],effects=new Map(),removed=[];
 let allocation=0x900000,receive,interval,now=1000,applyCalls=0,addCalls=0,nextHandle=10,reject=false,grant=true;
 class Ptr{
  constructor(v){this.n=Number(v?.n??v??0);}add(v){return new Ptr(this.n+v);}sub(v){return new Ptr(this.n-Number(v?.n??v));}equals(v){return this.n===v.n;}compare(v){return Math.sign(this.n-v.n);}isNull(){return !this.n;}toInt32(){return this.n|0;}toString(){return '0x'+this.n.toString(16);}
  readS32(){return (mem.get(this.n)||0)|0;}readU32(){return this.readS32()>>>0;}readU8(){return this.readU32();}readU16(){return this.readU32();}readFloat(){return mem.get(this.n)||0;}readDouble(){return this.readFloat();}readPointer(){return new Ptr(mem.get(this.n)||0);}
  writeS32(v){mem.set(this.n,v|0);}writeU32(v){mem.set(this.n,v>>>0);}writeU8(v){mem.set(this.n,v);}writeFloat(v){mem.set(this.n,v);}writeDouble(v){mem.set(this.n,v);}writePointer(v){mem.set(this.n,v.n);}
 }
 const ptr=v=>new Ptr(v),set=(a,v)=>mem.set(a,v),off=(t,n)=>profile.types[t].fields[n].offset;
 const base=0x100000,local=0x200000,pc=0x210000,world=0x220000,mode=0x230000,asc=0x240000,health=0x250000,hc=0x260000,ps=0x270000,quick=0x280000,item=0x290000,cls=0x2a0000,cdo=0x2b0000,move=0x2c0000,window=0x2d0000,vt=0x2e0000;
 function identity(a,index,serial){const ar=base+profile.object_array_rva;set(ar,0x300000);set(ar+20,100);set(0x300000,0x310000);set(0x310000+index*24,a);set(0x310000+index*24+16,serial);set(a+12,index);return{address:ptr(a).toString(),index,serial};}
 const owner=identity(local,1,11),authority=identity(mode,3,13),effect=identity(cls,6,16);identity(asc,2,12);identity(quick,4,14);identity(item,5,15);
 profile.world_rvas.forEach(v=>set(base+v,world));set(world+off('World','AuthorityGameMode'),mode);set(local+off('Actor','Role'),3);set(pc+off('Actor','Role'),3);
 set(pc+off('Controller','Pawn'),local);set(pc+off('Controller','PlayerState'),ps);set(ps+off('BP_PlayerState_C','TeamID'),0);set(local+off('Pawn','Controller'),pc);
 set(local+off('FPVCharacter','HealthComponent'),hc);set(local+off('FPVCharacter','HealthSet'),health);set(health+off('FPVHealthSet','Health')+12,100);set(local+off('Character','CharacterMovement'),move);set(move+off('CharacterMovementComponent','MovementMode'),1);
 set(local+off('FPVCharacter','AbilitySystemComponent'),asc);set(local+off('FPVCharacter','QuickBar'),quick);set(asc+32,local);set(quick+32,local);set(item+32,local);set(asc,vt);set(item,vt);set(vt+profile.native.process_event_slot_bytes,base+0x5000);
 set(cls+profile.survival.class_default_object_offset,cdo);set(cdo+16,cls);set(cdo+off('GameplayEffect','DurationPolicy'),1);
 const slots=quick+off('QuickBarComponent','Slots');set(slots,0x320000);set(slots+8,1);set(quick+off('QuickBarComponent','ActiveSlotIndex'),0);set(0x320000,item);
 const stack=item+off('InventoryItemInstance','StatTags')+off('GameplayTagStackContainer','Stacks');set(stack,0x330000);set(stack+8,3);
 const tags=profile.survival.tags,counts=new Map();
 [[tags.capacity.index,30],[tags.magazine.index,15],[tags.spare.index,90]].forEach(([tag,value],i)=>{const at=0x330000+i*profile.survival.stack_stride;set(at+off('GameplayTagStack','Tag'),tag);set(at+off('GameplayTagStack','StackCount'),value);counts.set(tag,at+off('GameplayTagStack','StackCount'));});
 const functions={'GA_WeaponFire_C.ApplySpread':'0x710000','BP_Character_Base_C.ReceiveTick':'0x720000'};
 profile.survival.qualified_functions.forEach((v,i)=>functions[v.function]=ptr(0x730000+i*0x1000).toString());
 const library=0x2f0000,libraryCdo=0x2f1000;identity(library,7,17);set(library+profile.survival.class_default_object_offset,libraryCdo);set(libraryCdo+16,library);set(libraryCdo+8,0x10);set(libraryCdo,vt);set(Number(functions['AbilitySystemBlueprintLibrary.GetActiveGameplayEffectTotalDuration'])+32,library);
 const spec=profile.survival.ammo_guard;spec.prefix_hex.match(/../g).forEach((v,i)=>set(base+spec.rva+i,parseInt(v,16)));if(badSite)set(base+spec.rva,0);
 const command={valid:true,age_ms:0,world:ptr(world).toString(),pc:ptr(pc).toString(),local:ptr(local).toString(),movement:ptr(move).toString(),window:ptr(window).toString(),local_team:0,local_identity:owner,generation:1,authority_mode:authority,menu_open:false,targets:[],config:{god:false,infinite_ammo:false,fly:false,speed:false,silent:false,through_obstacles:false},survival:{god_ready:true,ammo_ready:true,immunity_effect:effect,tags}};
 const tagCount=()=>1+[...effects.values()].filter(e=>e.grant).length; // independent spawn protection
 function NativeFunction(a){
  if(a.n===1)return()=>0;if(a.n===2)return()=>ptr(window);if(a.n===base+profile.native.get_max_speed_rva)return()=>600;
  if(a.n===base+0x5000)return(object,fn,q)=>{
   const name=Object.keys(functions).find(k=>functions[k]===fn.toString());
   if(name==='AbilitySystemComponent.GetGameplayTagCount'){assert(object.equals(ptr(asc)));assert(q.readU32()===tags.immunity.index);q.add(8).writeS32(tagCount());}
   else if(name==='AbilitySystemBlueprintLibrary.GetActiveGameplayEffectTotalDuration'){assert(object.equals(ptr(libraryCdo)));q.add(8).writeFloat(effects.has(q.readS32())?-1:0);}
   else if(name==='AbilitySystemComponent.BP_ApplyGameplayEffectToSelf'){
    applyCalls++;assert(object.equals(ptr(asc)));assert(q.readPointer().equals(ptr(cls)));assert(q.add(8).readFloat()===1);assert(q.add(16).readPointer().equals(ptr(base+profile.survival.immunity_context_vtable_rva)));assert(q.add(24).readPointer().isNull()&&q.add(32).readPointer().isNull());
    if(reject){q.add(40).writeS32(-1);q.add(44).writeU32(0);}else{const h=++nextHandle;effects.set(h,{grant});q.add(40).writeS32(h);q.add(44).writeU32(1);}
   }else if(name==='AbilitySystemComponent.RemoveActiveGameplayEffect'){
    assert(object.equals(ptr(asc)));assert(q.add(8).readS32()===-1);const h=q.readS32();removed.push(h);q.add(12).writeU8(effects.delete(h)?1:0);
   }else if(name==='InventoryItemInstance.AddStatTagStack'){
    addCalls++;assert(object.equals(ptr(item)));const tag=q.readU32(),n=q.add(8).readS32();assert(n>0&&n<=30);set(counts.get(tag),(mem.get(counts.get(tag))||0)+n);
   }else throw Error('unexpected event '+name);
  };
  throw Error('unexpected native '+a);
 }
 const sandbox={options:{base:ptr(base).toString(),functions,command},profile,ptr,Date:{now:()=>now},Process:{getCurrentThreadId:()=>1,getModuleByName:n=>n==='user32.dll'?{getExportByName:n=>ptr(n==='GetAsyncKeyState'?1:2)}:{base:ptr(base),size:0xb000000}},Memory:{alloc:()=>ptr(allocation+=0x1000),copy:(to,from,n)=>{for(let i=0;i<n;i++)set(to.n+i,mem.get(from.n+i)||0);}},NativeFunction,NativeCallback:function(f){return f;},Interceptor:{replace:()=>{},attach:(a,cb)=>{hooks.set(a.n,cb);return{detach:()=>hooks.delete(a.n)};}},recv:(t,cb)=>receive=cb,send:e=>messages.push(e),setInterval:f=>interval=f};
 vm.createContext(sandbox);vm.runInContext('const Echo={};\n'+fs.readFileSync('aeris/agent/03_math.js','utf8')+'\n'+fs.readFileSync('agent/drone_guidance.js','utf8')+'\n'+fs.readFileSync('agent/runtime.js','utf8'),sandbox);
 const update=()=>receive({payload:command});
 const tick=(pawn=local)=>{const frame=ptr(0x800000),state={};set(frame.n+0x10,Number(functions['BP_Character_Base_C.ReceiveTick']));const cb=hooks.get(base+profile.native.script_body_rva);cb.onEnter.call(state,[ptr(pawn),frame,ptr(0)]);cb.onLeave.call(state);};
 function consume({target=item,tag=tags.magazine.index,count=1}={}){
  const ctx={r14:ptr(target),rbx:ptr(tag),r8:ptr(count)},cb=hooks.get(base+spec.rva);if(cb)cb.onEnter.call({context:ctx});
  // Execute the verified native count<=0 branch after the interior hook.
  if(target===item&&ctx.r8.toInt32()>0&&counts.has(tag))set(counts.get(tag),Math.max(0,mem.get(counts.get(tag))-ctx.r8.toInt32()));return ctx.r8.toInt32();
 }
 return{command,update,tick,consume,interval:()=>interval(),advance:n=>now+=n,messages,effects,removed,tagCount,magazine:()=>mem.get(counts.get(tags.magazine.index)),spare:()=>mem.get(counts.get(tags.spare.index)),setMagazine:n=>set(counts.get(tags.magazine.index),n),applyCalls:()=>applyCalls,addCalls:()=>addCalls,reject:v=>reject=v,grant:v=>grant=v,role:n=>set(local+off('Actor','Role'),n),possess:n=>set(pc+off('Controller','Pawn'),n),itemOwner:n=>set(item+32,n),slot:n=>set(quick+off('QuickBarComponent','ActiveSlotIndex'),n),health:()=>mem.get(health+off('FPVHealthSet','Health')+12),local};
}
let f=fixture();f.tick();check(f.applyCalls()===0&&f.addCalls()===0,'new features stay disarmed initially');
f.command.config.god=true;f.update();f.tick(0x400000);check(f.applyCalls()===0,'foreign tick cannot activate protection');f.tick();
check(f.applyCalls()===1&&f.effects.size===1&&f.tagCount()===2,'own effect preserves independent protection');f.tick();check(f.applyCalls()===1,'steady protection does not stack each tick');check(f.health()===100,'activation does not rewrite health');
f.command.menu_open=true;f.command.config.god=false;f.update();f.tick();check(f.effects.size===0&&f.tagCount()===1&&f.removed[0]===11,'disable releases only own handle with menu open');
f.command.menu_open=false;f.reject(true);f.command.config.god=true;f.update();f.tick();const rejectedCalls=f.applyCalls();f.tick();check(f.effects.size===0&&f.applyCalls()===rejectedCalls,'rejection prevents repeated application until retoggle');
f.command.config.god=false;f.update();f.tick();f.reject(false);f.command.config.god=true;f.update();f.tick();check(f.effects.size===1,'retoggle permits a qualified retry');
f.effects.clear();f.advance(110);f.update();f.tick();check(f.effects.size===1&&f.tagCount()===2,'actual tag loss is detected and reacquired');
f.possess(0x400000);f.tick(0x400000);check(f.effects.size===0,'control loss restores recorded effect on game thread');check(f.removed.every(h=>h>=11),'natural protection handles are untouched');
f=fixture();f.command.config.god=true;f.role(2);f.update();f.tick();check(f.applyCalls()===0,'remote role cannot receive apparent God activation');
f=fixture();f.grant(false);f.command.config.god=true;f.update();f.tick();check(f.effects.size===0&&f.messages.some(e=>e.event==='god_effect_released'),'unconfirmed immunity application is released');
f=fixture();f.command.config.god=true;f.update();f.tick();f.command.stop=true;f.command.valid=false;f.update();f.interval();check(!f.messages.some(e=>e.event==='safe_to_detach'),'shutdown awaits real effect release');f.tick();f.interval();check(f.effects.size===0&&f.messages.some(e=>e.event==='safe_to_detach'),'shutdown releases effect before detach');
f=fixture();f.command.config.infinite_ammo=true;f.update();f.tick();check(f.magazine()===30&&f.addCalls()===1,'enable fills real inventory up to recorded magazine size');
for(let i=0;i<100;i++)f.consume();check(f.magazine()===30,'one hundred native inventory branches preserve magazine');
check(f.consume({tag:profile.survival.tags.spare.index})===0&&f.spare()===90,'own spare expenditure is prevented');check(f.consume({target:0x400000})===1,'foreign inventory is untouched');check(f.consume({tag:12345})===1,'non-ammo stats are untouched');
check(f.consume({tag:2**32+profile.survival.tags.magazine.index})===1,'numbered tag cannot impersonate ammo tag');check(f.consume({count:0})===0&&f.consume({count:-1})===-1,'non-positive operations are unchanged');
f.itemOwner(0x400000);check(f.consume()===1,'owner change rejects interception');f.itemOwner(f.local);f.slot(-1);check(f.consume()===1,'invalid active slot rejects interception');f.slot(0);
f.role(2);check(f.consume()===1,'authority checked at expense instruction');f.role(3);f.command.config.infinite_ammo=false;f.update();const before=f.magazine();check(f.consume()===1&&f.magazine()===before-1,'disable immediately restores normal inventory spending');
f=fixture();f.setMagazine(0);f.command.config.infinite_ammo=true;f.update();f.tick();check(f.magazine()===30,'empty magazine receives actual inventory ammo');
f=fixture({badSite:true});f.command.config.infinite_ammo=true;f.update();f.tick();check(f.magazine()===15&&f.consume()===1,'unqualified instruction cannot refill or suppress ammo');
f=fixture();f.command.config.infinite_ammo=true;f.update();f.tick();f.advance(200);check(f.consume()===1,'stale command cannot suppress consumption');
f=fixture();f.command.config.infinite_ammo=true;f.update();f.tick();f.command.stop=true;f.update();check(f.consume()===1,'stop immediately restores native consumption');check(!f.messages.some(e=>e.event==='agent_error'),'no swallowed survival runtime error');
console.log(checks+' survival control-flow checks passed (isolated engine contracts; no gameplay claim)');
