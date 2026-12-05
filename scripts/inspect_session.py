"""Hash-pinned, read-only ownership/network/physics snapshot. Never injects or invokes."""
import argparse
import hashlib
import json
import math
import pathlib
import struct
import time
from datetime import datetime, timezone

from read_only_process import Reader


class SessionReader:
    def __init__(self, pid):
        self.profile = json.loads((pathlib.Path(__file__).resolve().parents[1] / 'profiles/23452483.json').read_text())
        self.reader = Reader(pid)
        digest = hashlib.sha256(pathlib.Path(self.reader.modules[0][1]).read_bytes()).hexdigest()
        if digest != self.profile['sha256']:
            self.reader.close()
            raise RuntimeError('EXE SHA-256 mismatch')
        self.digest = digest
        self.pid = pid

    def close(self):
        self.reader.close()

    def offset(self, kind, field):
        return self.profile['types'][kind]['fields'][field]['offset']

    def name(self, value):
        r = self.reader
        pool = r.base + self.profile['name_pool_rva']
        block, offset = value >> 16, (value & 65535) * 2
        if block > r.val(pool + 8, 'I'):
            return ''
        data = r.val(pool + 16 + block * 8) + offset
        header = r.val(data, 'H')
        length = header >> 6
        if not 0 < length < 1024:
            return ''
        return r.read(data + 2, length * (2 if header & 1 else 1)).decode('utf-16le' if header & 1 else 'utf8', errors='replace')

    def identity(self, address):
        if not address:
            return None
        r = self.reader
        array = r.base + self.profile['object_array_rva']
        index = r.val(address + 12, 'i')
        if not 0 <= index < r.val(array + 20, 'i') or r.val(address + 8, 'I') & 0x18030:
            return None
        item = r.val(r.val(array) + (index // 65536) * 8) + (index % 65536) * 24
        if r.val(item) != address:
            return None
        return {'address': hex(address), 'index': index, 'serial': r.val(item + 16, 'i')}

    def describe(self, address):
        identity = self.identity(address)
        if not identity:
            return None
        return dict(identity, name=self.name(self.reader.val(address + 24, 'I')),
                    type=self.name(self.reader.val(self.reader.val(address + 16) + 24, 'I')))

    def property(self, address, wanted, expected_kind):
        """Resolve a field from the exact live FProperty chain, never guess its offset."""
        r = self.reader
        cls, seen = r.val(address + 16), set()
        while cls and cls not in seen and len(seen) < 64:
            seen.add(cls)
            prop, visited = r.val(cls + 0x50), set()
            while prop and prop not in visited and len(visited) < 1024:
                visited.add(prop)
                if self.name(r.val(prop + 0x20, 'I')) == wanted:
                    kind = self.name(r.val(r.val(prop + 8), 'I'))
                    offset, size = r.val(prop + 0x44, 'i'), r.val(prop + 0x34, 'i')
                    if kind != expected_kind or not 0 <= offset < 1048576:
                        raise RuntimeError('unexpected reflected field: ' + wanted)
                    return {'offset': offset, 'size': size, 'kind': kind}
                prop = r.val(prop + 0x18)
            cls = r.val(cls + 0x40)
        raise RuntimeError('reflected field unavailable: ' + wanted)

    def sample(self):
        r, off = self.reader, self.offset
        worlds = [r.val(r.base + value) for value in self.profile['world_rvas']]
        world = next((w for w in worlds if (self.describe(w) or {}).get('type') == 'World'), 0)
        if not world:
            raise RuntimeError('qualified world unavailable')
        gi = r.val(world + off('World', 'OwningGameInstance'))
        players = gi + off('GameInstance', 'LocalPlayers')
        if not 1 <= r.val(players + 8, 'i') <= 4:
            raise RuntimeError('local player unavailable')
        player = r.val(r.val(players))
        pc = r.val(player + off('Player', 'PlayerController'))
        pawn = r.val(pc + off('Controller', 'Pawn'))
        if not self.identity(pc) or not self.identity(pawn) or r.val(pawn + off('Pawn', 'Controller')) != pc:
            raise RuntimeError('live reciprocal soldier/controller unavailable')
        mode = r.val(world + off('World', 'AuthorityGameMode'))
        net = r.val(world + off('World', 'NetDriver'))
        movement = r.val(pawn + off('Character', 'CharacterMovement'))
        root = r.val(pawn + off('Actor', 'RootComponent'))
        hs = r.val(pawn + off('FPVCharacter', 'HealthSet'))
        if not all(self.identity(a) for a in (movement, root, hs)):
            raise RuntimeError('qualified soldier physics/health unavailable')
        before = [self.identity(a) for a in (world, pc, pawn, movement, root, hs)]
        connection = clients = None
        descriptors = {}
        if net and self.identity(net):
            for key, kind, size in [('ServerConnection', 'ObjectProperty', 8), ('ClientConnections', 'ArrayProperty', 16)]:
                descriptors[key] = self.property(net, key, kind)
                if descriptors[key]['size'] != size:
                    raise RuntimeError('unexpected reflected field size: ' + key)
            connection = r.val(net + descriptors['ServerConnection']['offset'])
            arr = net + descriptors['ClientConnections']['offset']
            clients, capacity = r.val(arr + 8, 'i'), r.val(arr + 12, 'i')
            if not 0 <= clients <= capacity <= 4096:
                raise RuntimeError('invalid connection array')
        position = struct.unpack('<ddd', r.read(root + 0x200, 24))
        velocity = struct.unpack('<ddd', r.read(movement + off('MovementComponent', 'Velocity'), 24))
        role = r.val(pawn + off('Actor', 'Role'), 'B')
        result = {'utc': datetime.now(timezone.utc).isoformat(), 'pid': self.pid, 'sha256': self.digest,
                  'world': self.describe(world), 'pawn': self.describe(pawn), 'movement': self.describe(movement),
                  'authority_game_mode': self.describe(mode), 'local_role': role,
                  'controller_role': r.val(pc + off('Actor', 'Role'), 'B'), 'net_driver': self.describe(net),
                  'server_connection': self.describe(connection), 'client_connections_count': clients,
                  'network_fields': descriptors, 'movement_mode': r.val(movement + off('CharacterMovementComponent', 'MovementMode'), 'B'),
                  'position_cm': position, 'velocity_cmps': velocity,
                  'health': r.val(hs + off('FPVHealthSet', 'Health') + 12, 'f')}
        if not all(math.isfinite(v) for v in (*position, *velocity, result['health'])):
            raise RuntimeError('non-finite physics/health')
        if before != [self.identity(a) for a in (world, pc, pawn, movement, root, hs)] or world not in [r.val(r.base + v) for v in self.profile['world_rvas']] or r.val(pc + off('Controller', 'Pawn')) != pawn:
            raise RuntimeError('session changed during snapshot')
        return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pid', type=int, required=True)
    parser.add_argument('--out', type=pathlib.Path, required=True)
    args = parser.parse_args()
    reader = SessionReader(args.pid)
    try:
        samples = []
        for _ in range(3):
            samples.append(reader.sample())
            time.sleep(0.2)
        args.out.parent.mkdir(parents=True, exist_ok=True)
        args.out.write_text(json.dumps(samples, indent=2) + '\n', encoding='utf8')
        last = samples[-1]
        print(json.dumps({'output': str(args.out), 'samples': len(samples),
                          'world': last['world']['name'], 'local_role': last['local_role'],
                          'authority_game_mode': last['authority_game_mode']['type'] if last['authority_game_mode'] else None,
                          'server_connection': last['server_connection'], 'incoming_connections': last['client_connections_count'],
                          'movement_mode': last['movement_mode'], 'health': last['health']}, indent=2))
    finally:
        reader.close()
