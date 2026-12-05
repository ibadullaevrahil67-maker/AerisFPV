"""Read-only loaded RPG/vehicle audit, positional PID; exact EXE hash required. Never invokes game APIs."""
import sys,pathlib,json,struct
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parent))
from inspect_session import SessionReader
s=SessionReader(int(sys.argv[1]))
try:
 r=s.reader;arr=r.base+s.profile['object_array_rva'];count=r.val(arr+20,'i');chunks=r.val(arr);matches=[];names={};vehicles=[]
 def name(i):
  if i not in names:names[i]=s.name(i)
  return names[i]
 if not 0<count<2000000:raise RuntimeError('bad object count')
 for start in range(0,count,65536):
  raw=r.read(r.val(chunks+start//65536*8),min(65536,count-start)*24)
  for i in range(len(raw)//24):
   a=struct.unpack_from('<Q',raw,i*24)[0]
   if not a:continue
   header=r.read(a,40)
   if len(header)!=40:continue
   _,flags,index,cls,n,_,outer=struct.unpack('<QIiQIIQ',header)
   if index!=start+i or flags&0x18030:continue
   label=name(n)
   if not any(x in label.lower() for x in ['rocket','rpg','grenade','projectile','inventory','vehicle','uaz']):continue
   class_header=r.read(cls,32)
   if len(class_header)!=32:continue
   kind=name(struct.unpack_from('<I',class_header,24)[0])
   if kind=='BP_UAZ3151_C' and len(vehicles)<32:
    root=r.val(a+s.offset('Actor','RootComponent'))
    info={'type':kind,'root_type':s.describe(root)['type'] if s.identity(root) else 'invalid','root_outer_matches':r.val(root+32)==a}
    if s.identity(root):info['extent_cm']=struct.unpack('<ddd',r.read(root+288,24))
    vehicles.append(info)
   if kind not in ['Class','BlueprintGeneratedClass','Function','SkeletalMesh','StaticMesh','SoundWave','NiagaraSystem']:continue
   owner_header=r.read(outer,32);owner=name(struct.unpack_from('<I',owner_header,24)[0]) if len(owner_header)==32 else ''
   matches.append({'name':label,'kind':kind,'owner':owner})
 out={'exe_sha256':s.digest,'method':'ReadProcessMemory only; no injection/API calls/writes/input','object_count':count,'matching_loaded_objects':matches,'vehicle_instances':vehicles,'limit':'Loaded objects only; absence does not prove absence in cooked packages'}
 pathlib.Path('work').mkdir(exist_ok=True)
 pathlib.Path('work/rpg-loaded-audit.json').write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf8')
 print(json.dumps({'sha256':s.digest,'vehicle_instances':vehicles,'rpg_matches':[x for x in matches if x['name'].lower().startswith(('rpg','bp_rpg','ga_rpg')) or 'rocket' in x['name'].lower()]},ensure_ascii=False,indent=2))
finally:s.close()
