"""Hash-pinned read-only player/operator relation audit. No injection, writes or game calls."""
import argparse
import json
import pathlib
import struct
import time
from datetime import datetime, timezone
from inspect_session import SessionReader


def audit(session):
    r = session.reader
    arr = r.base + session.profile['object_array_rva']
    count, chunks = r.val(arr + 20, 'i'), r.val(arr)
    if not 0 < count < 2000000:
        raise RuntimeError('invalid object count')
    objects, names = {}, {}
    def name(n):
        if n not in names: names[n] = session.name(n)
        return names[n]
    for start in range(0, count, 65536):
        data = r.read(r.val(chunks + start // 65536 * 8), min(65536, count-start) * 24)
        for i in range(len(data) // 24):
            address = struct.unpack_from('<Q', data, i*24)[0]
            header = r.read(address, 40)
            if len(header) != 40: continue
            _, flags, index, cls, n, _, outer = struct.unpack('<QIiQIIQ', header)
            if index == start+i and not flags & 0x18030:
                objects[address] = {'name': name(n), 'class': cls, 'outer': outer}
    def on(a): return objects.get(a, {}).get('name', '')
    def isa(a, wanted):
        cls, seen = objects.get(a, {}).get('class', 0), set()
        while cls and cls not in seen and len(seen) < 64:
            seen.add(cls)
            if on(cls) == wanted: return True
            cls = r.val(cls + 0x40)
        return False
    types = {}
    for a, o in objects.items():
        if on(o['class']) in ('Class', 'BlueprintGeneratedClass') and o['name'] in (
            'BP_Character_Base_C', 'BP_PlayerController_C', 'BP_Drone_Base_C', 'PlayerState', 'FPVDrone'):
            fields, prop, seen = [], r.val(a + 0x50), set()
            while prop and prop not in seen and len(seen) < 1024:
                seen.add(prop)
                field = {'name': name(r.val(prop+0x20, 'I')), 'kind': name(r.val(r.val(prop+8), 'I')),
                         'offset': r.val(prop+0x44, 'i'), 'size': r.val(prop+0x34, 'i')}
                fields.append(field); prop = r.val(prop+0x18)
            types[o['name']] = {'identity': session.identity(a), 'super': on(r.val(a+0x40)), 'fields': fields}
    def off(t, n):
        return next(f['offset'] for f in types[t]['fields'] if f['name'] == n)
    def describe(a):
        ident = session.identity(a)
        return dict(ident, type=on(objects.get(a, {}).get('class'))) if ident else None
    offp = session.offset
    soldiers = []
    for a in objects:
        if not isa(a, 'BP_Character_Base_C'): continue
        ps = r.val(a+offp('Pawn', 'PlayerState')) or r.val(a+off('BP_Character_Base_C','CurPlayerState'))
        pc = r.val(a+off('BP_Character_Base_C','PlayerController'))
        current = r.val(pc+offp('Controller','Pawn')) if isa(pc,'BP_PlayerController_C') else 0
        statepawn = r.val(ps+off('PlayerState','PawnPrivate')) if isa(ps,'BP_PlayerState_C') else 0
        soldiers.append({'soldier':describe(a), 'player_state':describe(ps), 'controller':describe(pc),
                         'controller_pawn':describe(current), 'state_pawn':describe(statepawn),
                         'controller_operator_matches': bool(isa(pc,'BP_PlayerController_C') and r.val(pc+off('BP_PlayerController_C','Operator'))==a),
                         'controller_drone_matches': bool(current and isa(pc,'BP_PlayerController_C') and r.val(pc+off('BP_PlayerController_C','Drone'))==current),
                         'pawn_is_drone':isa(current,'FPVDrone'), 'state_pawn_is_drone':isa(statepawn,'FPVDrone'),
                         'state_pawn_player_state_matches':bool(statepawn and r.val(statepawn+offp('Pawn','PlayerState'))==ps)})
    return {'utc':datetime.now(timezone.utc).isoformat(), 'sha256':session.digest, 'pid':session.pid,
            'method':'ReadProcessMemory only', 'types':types, 'soldiers':soldiers}

if __name__ == '__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--pid',type=int,required=True);p.add_argument('--out',type=pathlib.Path,required=True)
    p.add_argument('--samples',type=int,default=1);p.add_argument('--interval',type=float,default=1)
    args=p.parse_args();session=SessionReader(args.pid)
    try:
        samples=[]
        for i in range(max(1,min(120,args.samples))):
            sample=audit(session);samples.append(sample)
            args.out.parent.mkdir(parents=True,exist_ok=True)
            args.out.write_text(json.dumps(samples,indent=2)+'\n',encoding='utf8')
            print(json.dumps({'sample':i+1,'soldiers':len(sample['soldiers']),
                              'drone_possessions':sum(x['pawn_is_drone'] for x in sample['soldiers']),
                              'drone_state_pawns':sum(x['state_pawn_is_drone'] for x in sample['soldiers'])}),flush=True)
            if i+1<args.samples:time.sleep(max(0.1,min(5,args.interval)))
    finally:session.close()
