"""Hash-pinned read-only drone health, ownership and engine bounds audit."""
import argparse, json, pathlib, struct, math
from inspect_session import SessionReader
from inspect_labels import audit

if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int,required=True);p.add_argument('--out',type=pathlib.Path,required=True)
    args=p.parse_args();s=SessionReader(args.pid)
    try:
        live=audit(s);r=s.reader;fields={}
        for owner,keys in {'FPVDrone':['HealthSet','HealthComponent'],
                           'BP_Drone_Base_C':['Body','bIsBroken']}.items():
            fields[owner]={f['name']:{k:v for k,v in f.items() if k!='name'}
                           for f in live['types'][owner]['fields'] if f['name'] in keys}
            if set(fields[owner])!=set(keys):raise RuntimeError('missing reflected drone fields')
        # Resolve the live native BoolProperty mask, in addition to its reflected offset.
        cls=int(live['types']['BP_Drone_Base_C']['identity']['address'],16);seen=set();mask=None
        while cls and cls not in seen:
            seen.add(cls)
            if s.name(r.val(cls+24,'I'))=='BP_Drone_Base_C':
                prop=r.val(cls+0x50);visited=set()
                while prop and prop not in visited:
                    visited.add(prop)
                    if s.name(r.val(prop+0x20,'I'))=='bIsBroken':mask=r.val(prop+0x73,'B');break
                    prop=r.val(prop+0x18)
                break
            cls=r.val(cls+0x40)
        if mask!=255:raise RuntimeError('unexpected live bIsBroken BoolProperty mask')
        fields['BP_Drone_Base_C']['bIsBroken']['mask']=mask
        code_rva=0x3e6fe67
        code=r.read(r.base+code_rva,63)
        expected=bytes.fromhex('0f1080080100000f114500f20f108818010000f20f114d100f1080200100000f1106f20f108830010000f20f114e10f20f108038010000660f5ac0f30f1101')
        if code!=expected:raise RuntimeError('GetComponentBounds native body mismatch')
        entries=[]
        for item in live['soldiers']:
            d=item['state_pawn']
            if not item['state_pawn_is_drone'] or not item['state_pawn_player_state_matches'] or not d:continue
            a=int(d['address'],16);before=s.identity(a)
            body=r.val(a+fields['BP_Drone_Base_C']['Body']['offset'])
            hs=r.val(a+fields['FPVDrone']['HealthSet']['offset']);hc=r.val(a+fields['FPVDrone']['HealthComponent']['offset'])
            if not before or not all(s.identity(x) for x in (body,hs,hc)):continue
            raw=r.read(body+264,56)
            if len(raw)!=56:continue
            center=struct.unpack_from('<ddd',raw);extent=struct.unpack_from('<ddd',raw,24);radius=struct.unpack_from('<d',raw,48)[0]
            health=r.val(hs+s.offset('FPVHealthSet','Health')+12,'f')
            death=r.val(hc+s.offset('FPVHealthComponent','DeathState'),'B')
            if not all(math.isfinite(x) for x in (*center,*extent,radius,health)):continue
            if before!=s.identity(a) or body!=r.val(a+fields['BP_Drone_Base_C']['Body']['offset']):continue
            entries.append({'drone_type':d['type'],'body_type':s.describe(body)['type'],
                            'body_outer_matches':r.val(body+32)==a,'extent_cm':extent,'radius_cm':radius,
                            'health':health,'death_state':death,'broken':r.val(a+1040,'B')})
        result={'inspected_utc':live['utc'],'exe_sha256':s.digest,'method':'ReadProcessMemory only; no native calls/injection/writes',
                'types':fields,'component_bounds':{'origin_offset':264,'extent_offset':288,'radius_offset':312,
                    'reader_exec_rva':0x3e6fcf0,'code_rva':code_rva,'code_hex':code.hex()},'observations':entries}
        args.out.parent.mkdir(parents=True,exist_ok=True);args.out.write_text(json.dumps(result,indent=2)+'\n',encoding='utf8')
        print(json.dumps({'observations':len(entries),'types':fields,'bounds':result['component_bounds'],'drones':entries},ensure_ascii=False))
    finally:s.close()
