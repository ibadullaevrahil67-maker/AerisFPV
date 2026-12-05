"""Hash-pinned read-only fire-graph/trace ABI audit; no injection or game calls."""
import argparse
import json
import pathlib
import struct

from inspect_session import SessionReader


def audit(pid):
    session = SessionReader(pid)
    try:
        r, profile = session.reader, session.profile
        array = r.base + profile['object_array_rva']
        count, chunks = r.val(array + 20, 'i'), r.val(array)
        if not 0 < count < 2000000:
            raise RuntimeError('invalid object count')
        objects, names = {}, {}

        def name(value):
            if value not in names:
                names[value] = session.name(value)
            return names[value]

        for start in range(0, count, 65536):
            size = min(65536, count - start) * 24
            data = r.read(r.val(chunks + (start // 65536) * 8), size)
            if len(data) != size:
                raise RuntimeError('object chunk unavailable')
            for index in range(len(data) // 24):
                address = struct.unpack_from('<Q', data, index * 24)[0]
                header = r.read(address, 40)
                if len(header) != 40:
                    continue
                _, flags, actual, cls, n, _, outer = struct.unpack('<QIiQIIQ', header)
                if actual == start + index and not flags & 0x18030:
                    objects[address] = {'name': name(n), 'class': cls, 'outer': outer}

        def object_name(address):
            return objects.get(address, {}).get('name', '')

        functions = {object_name(o['outer']) + '.' + o['name']: a
                     for a, o in objects.items() if object_name(o['class']) == 'Function'}
        selected = ['KismetSystemLibrary.LineTraceSingleForObjects',
                    'KismetSystemLibrary.SphereTraceSingleForObjects',
                    'PrimitiveComponent.K2_LineTraceComponent',
                    'BFL_Combat_C.ProcessCombatHit',
                    'GA_WeaponFire_C.ExecuteUbergraph_GA_WeaponFire']
        output = {'sha256': session.digest, 'pid': pid,
                  'method': 'ReadProcessMemory only; no native calls, injection or writes',
                  'functions': [], 'callsites': []}
        for key in selected:
            address = functions.get(key)
            if not address or not session.identity(address):
                raise RuntimeError('qualified function missing: ' + key)
            fields, prop, seen = [], r.val(address + 0x50), set()
            while prop and prop not in seen and len(seen) < 1024:
                seen.add(prop)
                fields.append({'name': name(r.val(prop + 0x20, 'I')),
                               'offset': r.val(prop + 0x44, 'i'), 'size': r.val(prop + 0x34, 'i')})
                prop = r.val(prop + 0x18)
            if prop:
                raise RuntimeError('invalid property chain')
            item = {'function': key, 'exec_rva': hex(r.val(address + 0xd8) - r.base),
                    'flags': hex(r.val(address + 0xb0, 'I')),
                    'parms': r.val(address + 0xb4, 'B'), 'size': r.val(address + 0xb6, 'H'),
                    'fields': fields}
            if key.startswith('GA_WeaponFire_C.'):
                length, capacity = r.val(address + 0x68, 'i'), r.val(address + 0x6c, 'i')
                if not 0 < length <= capacity <= 1048576:
                    raise RuntimeError('invalid fire graph script')
                code = r.read(r.val(address + 0x60), length)
                if len(code) != length:
                    raise RuntimeError('fire graph unavailable')
                references = []
                for target in selected[:-1]:
                    needle, offset = struct.pack('<Q', functions[target]), 0
                    while (offset := code.find(needle, offset)) >= 0:
                        references.append({'function': target, 'byte_offset': offset})
                        offset += 8
                item['script_bytes'] = length
                item['embedded_function_references'] = references
                item['virtual_name_candidates'] = [
                    {'byte_offset': i, 'opcode': hex(code[i]), 'name': n}
                    for i in range(len(code) - 13) if code[i] in (0x1b, 0x45)
                    if (n := name(struct.unpack_from('<I', code, i + 1)[0])) in
                    ('Trace', 'ProcessCombatHit', 'ApplySpread')]
                item['reference_limit'] = 'Validated pointer/name matches; not a complete bytecode control-flow proof'
            output['functions'].append(item)
        for phase, trace in [('aim', profile['obstacle_trace']),
                             ('muzzle', profile['obstacle_trace']['muzzle_trace'])]:
            site, native = trace['callsite_rva'], trace['native_trace_rva']
            code = r.read(r.base + site, 5)
            if len(code) != 5 or code[0] != 0xe8 or site + 5 + struct.unpack('<i', code[1:])[0] != native:
                raise RuntimeError('trace callsite mismatch: ' + phase)
            output['callsites'].append({'phase': phase, 'rva': hex(site), 'bytes': code.hex(),
                                        'target_rva': hex(native),
                                        'native_prefix': r.read(r.base + native, 16).hex()})
        return output
    finally:
        session.close()


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--pid', type=int, required=True)
    cli.add_argument('--out', type=pathlib.Path, required=True)
    args = cli.parse_args()
    result = audit(args.pid)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, ensure_ascii=False, indent=2) + '\n', encoding='utf8')
    print(json.dumps({'output': str(args.out), 'functions': len(result['functions']),
                      'verified_callsites': result['callsites']}))
