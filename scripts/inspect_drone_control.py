"""Read-only exact-build drone control reflection audit; never injects or invokes."""
import argparse,json,pathlib,struct
from inspect_session import SessionReader

def audit(pid):
 s=SessionReader(pid)
 try:
  r=s.reader; arr=r.base+s.profile['object_array_rva']; count=r.val(arr+20,'i'); chunks=r.val(arr); objects={}; names={}
  def name(n):
   if n not in names:names[n]=s.name(n)
   return names[n]
  if not 0<count<2000000:raise RuntimeError('invalid object count')
  for start in range(0,count,65536):
   data=r.read(r.val(chunks+start//65536*8),min(65536,count-start)*24)
   for i in range(len(data)//24):
    a=struct.unpack_from('<Q',data,i*24)[0]; h=r.read(a,40)
    if len(h)!=40:continue
    _,flags,idx,cls,n,_,outer=struct.unpack('<QIiQIIQ',h)
    if idx==start+i and not flags&0x18030:objects[a]={'name':name(n),'class':cls,'outer':outer}
  def on(a):return objects.get(a,{}).get('name','')
  def fields(a):
   f=r.val(a+0x50);seen=set();out=[]
   while f and f not in seen and len(seen)<2048:
    seen.add(f);kind=name(r.val(r.val(f+8),'I')); x={'name':name(r.val(f+0x20,'I')),'kind':kind,'offset':r.val(f+0x44,'i'),'size':r.val(f+0x34,'i'),'flags':hex(r.val(f+0x38))}
    if kind=='BoolProperty':x['mask']=r.val(f+0x73,'B')
    out.append(x);f=r.val(f+0x18)
   return out
  def isa(a,wanted):
   c=objects.get(a,{}).get('class',0);seen=set()
   while c and c not in seen and len(seen)<64:
    seen.add(c)
    if on(c) in wanted:return True
    c=r.val(c+0x40)
   return False
  selected=['FPVDrone','BP_Drone_Base_C','BP_Drone_FPV_C','BP_Kamikaze_C','BP_PlayerController_C','SmoothSync','BP_DroneMovementComponent_C','DroneMovementComponent','WorldSettings','FloatingPawnMovement','IMUComponent','DroneComponent','PrimitiveComponent','Pawn','Controller']
  out={'sha256':s.digest,'method':'ReadProcessMemory only; no injection, writes, native calls or input','classes':{},'functions':{},'instances':[]}
  for a,o in objects.items():
   cls=on(o['class']); n=o['name'];owner=on(o['outer'])
   if cls in ('Class','BlueprintGeneratedClass') and (n in selected or ('drone' in n.lower() and not n.startswith('SKEL_'))):out['classes'][n]={'identity':s.identity(a),'super':on(r.val(a+0x40)),'size':r.val(a+0x58,'i'),'fields':fields(a)}
   if cls=='Function' and ((owner=='KismetSystemLibrary' and n in ['SphereTraceSingleForObjects','SphereTraceSingle','BoxTraceSingle']) or (owner in selected and owner not in ['Pawn','Controller','PrimitiveComponent','SmoothSync']) or (owner in ['Pawn','Controller','PrimitiveComponent','SmoothSync'] and any(t in n.lower() for t in ['input','velocity','force','torque','rotation','state','sync','teleport','mass','gravity','simulating','collision']))):
    ln=r.val(a+0x68,'i');code=r.read(r.val(a+0x60),ln) if 0<ln<200000 else b''
    native=r.val(a+0xd8);out['functions'][owner+'.'+n]={'identity':s.identity(a),'exec_rva':native-r.base,'prefix':r.read(native,16).hex(),'flags':r.val(a+0xb0,'I'),'parms':r.val(a+0xb4,'B'),'size':r.val(a+0xb6,'H'),'fields':fields(a),'script_bytes':len(code),'script_hex':code.hex()}
   if isa(a,{'BP_Drone_Base_C'}) and not r.val(a+8,'I')&0x30:out['instances'].append({'identity':s.identity(a),'class':cls,'controller':s.describe(r.val(a+s.offset('Pawn','Controller'))),'root':s.describe(r.val(a+s.offset('Actor','RootComponent'))), 'force_rva':r.val(r.val(r.val(a+928))+0x718)-r.base, 'force_prefix':r.read(r.val(r.val(r.val(a+928))+0x718),32).hex()})
  for f in out['functions'].values():
   code=bytes.fromhex(f['script_hex']);refs=[]
   for target,o in objects.items():
    if on(o['class'])!='Function':continue
    pos=code.find(struct.pack('<Q',target))
    if pos>=0:refs.append({'function':on(o['outer'])+'.'+o['name'],'byte':pos})
   f['references']=refs
   f['virtual_names']=[{'byte':i,'opcode':hex(code[i]),'name':n} for i in range(len(code)-13) if code[i] in (0x1b,0x45) if (n:=name(struct.unpack_from('<I',code,i+1)[0]))]
   f['property_refs']=[]
   if f is out['functions'].get('BP_Drone_FPV_C.ExecuteUbergraph_BP_Drone_FPV'):
    for ca,co in objects.items():
     if on(co['class']) not in ('Class','BlueprintGeneratedClass','Function'):continue
     prop=r.val(ca+0x50); seen=set()
     while prop and prop not in seen and len(seen)<2048:
      seen.add(prop);at=code.find(struct.pack('<Q',prop))
      if at>=0:f['property_refs'].append({'owner':co['name'],'name':name(r.val(prop+0x20,'I')),'offset':r.val(prop+0x44,'i'),'size':r.val(prop+0x34,'i'),'byte':at})
      prop=r.val(prop+0x18)
  worlds=[r.val(r.base+x) for x in s.profile['world_rvas']]; world=next((w for w in worlds if (s.describe(w) or {}).get('type')=='World'),0)
  gi=r.val(world+s.offset('World','OwningGameInstance'));lp=r.val(r.val(gi+s.offset('GameInstance','LocalPlayers')));pc=r.val(lp+s.offset('Player','PlayerController'));pawn=r.val(pc+s.offset('Controller','Pawn'))
  out['level_world_settings_field']=s.property(r.val(world+s.offset('World','PersistentLevel')),'WorldSettings','ObjectProperty');out['world_settings']=[dict(s.describe(a), fields={f['name']:r.val(a+f['offset'],'f') for f in fields(o['class']) if 'gravity' in f['name'].lower() and f['kind']=='FloatProperty'}) for a,o in objects.items() if isa(a,{'WorldSettings'}) and not r.val(a+8,'I')&0x30];out['local']={'world':s.describe(world),'controller':s.describe(pc),'pawn':s.describe(pawn),'role':r.val(pawn+s.offset('Actor','Role'),'B')}
  return out
 finally:s.close()
if __name__=='__main__':
 p=argparse.ArgumentParser(description=__doc__);p.add_argument('--pid',type=int,required=True);p.add_argument('--out',type=pathlib.Path,required=True);a=p.parse_args();o=audit(a.pid);a.out.parent.mkdir(parents=True,exist_ok=True);a.out.write_text(json.dumps(o,indent=2)+'\n',encoding='utf8');print(json.dumps({'classes':list(o['classes']),'functions':len(o['functions']),'instances':o['instances'],'local':o['local']}))

