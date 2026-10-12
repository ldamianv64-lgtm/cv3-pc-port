"""Makes src/game/enemy_kinds.cpp (the enemy randomizer's tables) from
spawn logs: run every trace with --spawn-log first, e.g.

    for t in walkthrough_1 walkthrough_2 walkthrough_3 misc; do
        build/cv3.exe --headless --trace traces/castlevania3_$t --spawn-log build/spawns_$t.txt
    done
    python tools/enemy_census.py build/spawns_*.txt > src/game/enemy_kinds.cpp

An enemy kind is an object id with the AI script a spawner gives it; its
art is the sprite CHR banks, sprite palette and ram_00B0_oam_flag of the
rooms where it spawns (the most seen), and for ground enemies how far below
its Y its floor is (the most seen "floor"). A spawner type is a stream when
one spawner made 6 or more enemies in one stay in a room.
"""
import collections
import sys

# What kind of place each enemy needs (looked up by eye from the census'
# pictures). Not listed: bosses (below $40), the Medusa heads (below), the
# bone dragon $59 (two objects, scripts $2E and $2C in slots 1 and 8, made
# together by spawner type $43's step_8CD9: one alone breaks, so neither it
# nor its spawner is changed), and $71-$76 (the rooms' special objects).
GROUND, AIR, WATER, CEILING = 'kGround', 'kAir', 'kWater', 'kCeiling'
PLACE = {
    0x48: GROUND,   # zombie
    0x49: AIR,      # hooded ghost
    0x4A: AIR,      # bat
    0x4C: AIR,      # floating skull
    0x4D: GROUND,   # bone-throwing skeleton
    0x4E: GROUND,   # skeleton
    0x4F: AIR,
    0x50: AIR,
    0x51: GROUND,   # hunchback (hops)
    0x52: AIR,      # bird
    0x53: GROUND,
    0x54: GROUND,
    0x55: GROUND,
    0x56: GROUND,   # bone pillar
    0x57: GROUND,   # red skeleton
    0x58: WATER,    # fishman
    0x5A: AIR,      # ghost
    0x5B: GROUND,
    0x5C: GROUND,
    0x5D: CEILING,  # spider
    0x5E: GROUND,
    0x5F: AIR,      # owl
    0x60: GROUND,   # mud man
    0x61: GROUND,   # swamp frog
    0x62: GROUND,
    0x63: GROUND,   # armour knight
    0x64: AIR,
    0x65: AIR,      # harpy
    0x66: GROUND,
    0x67: GROUND,   # armour knight
}
# The Medusa heads' spawners make random enemies (for the air), but no
# spawner makes Medusa heads (kNone: never given).
MEDUSA_HEAD = 0x4B
SPAWNER_ONLY = {MEDUSA_HEAD: AIR}
# The bosses that can fight in each other's rooms: drawn with sprites and
# spawned alone (step_8EEB). Staying: those made of several objects by
# their own spawner steps ($05 six, $08 two, $0A four), the serpent / bone
# dragon $06, the coffin rooms' $09, the final stage's $0C (its body drawn
# by IRQs) and Dracula $0D.
MOVABLE_BOSSES = {0x01, 0x02, 0x03, 0x04, 0x07, 0x0B}


def main(paths):
    arts = collections.defaultdict(collections.Counter)   # (id, script) -> Counter of (banks, palette, b0)
    floors = collections.defaultdict(collections.Counter)   # (id, script) -> Counter of floor distances
    rooms = {}                                              # (id, script) -> first room
    type_ids = collections.defaultdict(set)
    type_most = collections.defaultdict(int)
    boss_rooms = {}                                         # (id, room) -> spawner type
    boss_arts = collections.defaultdict(collections.Counter)  # (id, room) -> Counter of art
    for path in paths:
        run, room = collections.Counter(), None
        for line in open(path):
            w = line.split()
            if len(w) > 4 and w[3] == 'BOSS':
                art = (tuple(int(b, 16) for b in w[w.index('banks') + 1:w.index('banks') + 9]),
                       tuple(int(p, 16) for p in w[w.index('pal') + 1:w.index('pal') + 17]),
                       int(w[w.index('b0') + 1], 16))
                boss_arts[(int(w[7], 16), w[2])][art] += 1
                continue
            if len(w) < 4 or w[3] != 'SPAWN':
                continue
            d = dict(zip(w[4:w.index('banks')][0::2], w[4:w.index('banks')][1::2]))
            banks = [int(b, 16) for b in w[w.index('banks') + 1:w.index('banks') + 9]]
            pal = [int(p, 16) for p in w[w.index('pal') + 1:w.index('pal') + 17]]
            b0 = int(w[w.index('b0') + 1], 16)
            if w[2] != room:
                run.clear()
                room = w[2]
            spawner_type, obj = int(d['type'], 16), int(d['id'], 16)
            if obj in MOVABLE_BOSSES:
                boss_rooms.setdefault((obj, w[2]), spawner_type)
            run[(d['spawner'], spawner_type)] += 1
            type_most[spawner_type] = max(type_most[spawner_type], run[(d['spawner'], spawner_type)])
            type_ids[spawner_type].add(obj)
            key = (obj, int(d['script'], 16))
            if obj in PLACE or obj in SPAWNER_ONLY:
                arts[key][(tuple(banks), tuple(pal), b0)] += 1
                rooms.setdefault(key, room)
                if 'floor' in d and int(d['floor']) >= 0:
                    floors[key][int(d['floor'])] += 1
    # The art seen most (not the first: a room may still be loading then).
    kinds = {k: (rooms[k],) + tuple(c.most_common(1)[0][0]) for k, c in arts.items()}

    out = []
    out.append('// Made by tools/enemy_census.py from the traces\' spawn logs: do not edit.')
    out.append('#include "game/randomizer.h"')
    out.append('')
    out.append('namespace game::randomizer {')
    out.append('')
    out.append('const EnemyKind kEnemyKinds[] = {')
    for (obj, script), (room, banks, pal, b0) in sorted(kinds.items()):
        place = PLACE.get(obj, 'kNone')
        feet = floors[(obj, script)].most_common(1)[0][0] if place == GROUND and floors[(obj, script)] else -1
        out.append('    {0x%02X, 0x%02X, %s, 0x%02X, {{%s}, {%s}}, %d},   // %s' % (
            obj, script, place, b0, ', '.join('0x%03X' % b for b in banks),
            ', '.join('0x%02X' % p for p in pal), feet, room))
    # The bosses, by room (a boss's look and stage variant can differ by room).
    nbosses = 0
    for (obj, room), t in sorted(boss_rooms.items()):
        if not boss_arts.get((obj, room)):
            continue
        banks, pal, b0 = boss_arts[(obj, room)].most_common(1)[0][0]
        out.append('    {0x%02X, 0x00, kBoss, 0x%02X, {{%s}, {%s}}, -1},   // %s' % (
            obj, b0, ', '.join('0x%03X' % b for b in banks), ', '.join('0x%02X' % p for p in pal), room))
        nbosses += 1
    out.append('};')
    out.append('const int kEnemyKindCount = %d;' % (len(kinds) + nbosses))
    out.append('')
    out.append('// By spawner type ($00-$7F): the place its enemies need, kNone for the')
    out.append('// types left alone (bosses, the bone dragon, special objects); and whether')
    out.append('// it is a stream.')
    out.append('const SpawnerKind kSpawnerKinds[0x80] = {')
    for t in range(0x80):
        ids = type_ids.get(t, set())
        if ids and ids <= MOVABLE_BOSSES:
            out.append('    {kBoss, false},   // %02X: boss %s' % (t, ' '.join('$%02X' % i for i in sorted(ids))))
            continue
        places = {PLACE.get(i, SPAWNER_ONLY.get(i)) for i in ids}
        if not ids or None in places or len(places) != 1:
            out.append('    {kNone, false},   // %02X' % t)
            continue
        out.append('    {%s, %s},   // %02X: %s, at most %d from one spawner' % (
            places.pop(), 'true' if type_most[t] >= 6 else 'false', t,
            ' '.join('$%02X' % i for i in sorted(ids)), type_most[t]))
    out.append('};')
    out.append('')
    out.append('}  // namespace game::randomizer')
    print('\n'.join(out))


main(sys.argv[1:])
