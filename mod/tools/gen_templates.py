"""Makes the Studio sample maps shipped with the mod ("Create a new studio map" > Sample map), with gen_vxl.py's writer:
Data/Studio/resources/tmpl_<name>.vxl and the list Data/Studio/templates.json. Our own designs, in blocks every player has
(no theme needed). The samples made from the game's own maps are another thing: launcher/StudioSamples.cs makes those on
each player's PC.

Blocks are ids of the game's resource/voxel/voxel_list.csv; what is two blocks high takes the id of its upper half too
(voxel/VoxelProp.json "group"). Every place is (x, y, z), z up, from the map's own corner; it ends up in the middle of the world.
Usage: gen_templates.py            (writes the maps and the list)
"""
import json
import random
import struct
from pathlib import Path

import gen_vxl

STUDIO = Path(__file__).resolve().parent.parent / "server" / "CSNZ_Server" / "bin" / "Data" / "Studio"

SPAWN, EMPTY_TOP, BOX_TOP, SLAB_TOP = 81, 3, 4, None
# whole blocks
ASPHALT, DARK, TILE, CONCRETE, METAL, BRICK = 5, 6, 9, 14, 36, 18
SAND, SANDSTONE, SAND_FLOOR, GRASS, DIRT, ROCK = 185, 184, 186, 1392, 1167, 1105
WOOD, PLASTER, GREY_WALL, WHITE, STONE, STONE_FLOOR = 321, 258, 257, 1619, 1878, 1130
BEIGE, PALE = 1622, 44
RED, BLUE, YELLOW, GREEN = 100, 120, 110, 115
# furniture: one block, or two with what goes above
CHAIR, TABLE, FLOWERPOT, TRASH, DESK, TIRE, DRUM_BLUE, DRUM_RED, MARKETBOX, CABINET = 326, 1214, 328, 549, 545, 563, 518, 519, 446, 511
LAMP, TUB, SINK, TOILET, OAKBOX, WOODBOX, STRAW, GLOBE = 347, 1302, 559, 557, 1313, 1448, 1321, 1330
TALL = {552: 4, 512: 4, 535: 4, 736: 4, 830: 4, 506: 4}  # fridge, cabinet, phone box, locker, arcade, cash machine
FRIDGE, TALL_CABINET, PHONE, LOCKER, ARCADE, CASH = TALL


# props of several blocks: size, and the block of each cell (x fastest, then y, then z; None = left as it is).
# B = __FAKE_BOX (solid), E = __FAKE_EMPTY; the named one carries the model
B, E = BOX_TOP, EMPTY_TOP
NEST, SHOP, MINISHOP, GACHA, SPECIALIST = 1748, 1749, 1750, 1751, 1752  # Scenario TX's things
PROPS = {
    NEST: ((2, 2, 3), [B, B, NEST] + [B] * 9), SHOP: ((1, 1, 2), [SHOP, E]), SPECIALIST: ((1, 1, 2), [SPECIALIST, B]),
    MINISHOP: ((3, 1, 3), [B, MINISHOP] + [B] * 7), GACHA: ((3, 1, 3), [B, GACHA] + [B] * 7),
    1772: ((1, 1, 2), [1772, 360]), 1775: ((4, 2, 2), [B] * 6 + [1775, B, E, 360, 360, E, E, 360, 360, E]),
    1780: ((3, 1, 2), [B, 1780, B, B, B, B]), 1784: ((2, 1, 2), [B, 1784, B, B]), 1796: ((3, 1, 1), [B, 1796, B]),
    1805: ((1, 1, 4), [1805, B, B, B]), 1826: ((11, 3, 4), [B] * 27 + [1826] + [B] * 104), 1827: ((2, 1, 2), [B, 1827, E, B]),
    1791: ((3, 3, 1), [None] * 7 + [1791, None]), 1777: ((3, 3, 1), [None] * 7 + [1777, None]),
}
DRUM, CAR, BROKEN_WALL, GASBOX, LONG_DESK, BURNT_TREE, BUS, MOTORBIKE, ASHES, RUBBLE = 1772, 1775, 1780, 1784, 1796, 1805, 1826, 1827, 1791, 1777


class Map:
    def __init__(self):
        self.b = {}

    def set(self, x, y, z, block):
        if block:
            self.b[x, y, z] = block
        else:
            self.b.pop((x, y, z), None)
        if block in TALL:
            self.b[x, y, z + 1] = TALL[block]

    def fill(self, x0, y0, z0, x1, y1, z1, block):
        """both ends included"""
        for z in range(z0, z1 + 1):
            for y in range(y0, y1 + 1):
                for x in range(x0, x1 + 1):
                    self.set(x, y, z, block)

    def walls(self, x0, y0, z0, x1, y1, z1, block):
        self.fill(x0, y0, z0, x1, y0, z1, block)
        self.fill(x0, y1, z0, x1, y1, z1, block)
        self.fill(x0, y0, z0, x0, y1, z1, block)
        self.fill(x1, y0, z0, x1, y1, z1, block)

    def door(self, x, y, z, along_x=True, wide=2, high=3):
        for i in range(wide):
            for h in range(high):
                self.set(x + (i if along_x else 0), y + (0 if along_x else i), z + h, 0)

    def stairs(self, x, y, z, steps, dx, dy, wide, block):
        """one block up for each block forward, filled below"""
        for i in range(steps):
            for w in range(wide):
                px, py = x + dx * i + (w if dy else 0), y + dy * i + (w if dx else 0)
                for h in range(i + 1):
                    self.set(px, py, z + h, block)

    def prop(self, x, y, z, prop):
        (w, d, h), cells = PROPS[prop]
        assert len(cells) == w * d * h, prop
        for i, block in enumerate(cells):
            at = x + i % w, y + i // w % d, z + i // w // d
            if block:
                assert at not in self.b, (prop, at, self.b[at])
                self.b[at] = block

    def spawn(self, x, y, z):
        self.set(x, y, z, SPAWN)
        self.set(x, y, z + 1, EMPTY_TOP)

    def save(self, name, mode=39, players=10):
        xs, ys, zs = zip(*self.b)
        assert min(zs) >= 0 and max(zs) < 190
        ox = (gen_vxl.CHUNKS_X * 16 - (max(xs) + min(xs))) // 2
        oy = (gen_vxl.CHUNKS_Y * 16 - (max(ys) + min(ys))) // 2
        chunks = {}
        for (x, y, z), block in self.b.items():
            x, y, z = x + ox, y + oy, z + 1
            c = chunks.setdefault((x // 16, y // 16, z // 16), [0] * 4096)
            c[z % 16 * 256 + y % 16 * 16 + x % 16] = block
        body = gen_vxl.world([gen_vxl.chunk(*at, c) for at, c in sorted(chunks.items())], mode, players)
        raw = gen_vxl.pack(body)
        assert gen_vxl.unpack(raw) == body
        (STUDIO / "resources" / f"tmpl_{name}.vxl").write_bytes(raw)
        print(f"tmpl_{name}.vxl: {len(self.b)} blocks, {len(raw)} bytes")


def warehouse():
    """Two bases, three lanes between them and a walkway above: team fights."""
    m, w, d = Map(), 72, 44
    m.fill(0, 0, 0, w, d, 0, ASPHALT)
    m.fill(0, 18, 0, w, 26, 0, TILE)
    m.walls(0, 0, 1, w, d, 9, METAL)
    for x in (12, 60):  # the bases' walls, with three ways out
        m.fill(x, 1, 1, x, d - 1, 6, CONCRETE)
        for y in (5, 20, 35):
            m.door(x, y, 1, False, 4, 4)
    for x0, y0, color in ((20, 6, RED), (20, 33, BLUE), (44, 6, BLUE), (44, 33, RED)):  # containers
        m.fill(x0, y0, 1, x0 + 8, y0 + 4, 3, color)
    m.fill(24, 8, 4, 29, 9, 6, YELLOW)
    m.fill(43, 35, 4, 48, 36, 6, GREEN)
    for x in (28, 43):
        m.fill(x, 14, 1, x + 1, 16, 2, CONCRETE)
        m.fill(x, 28, 1, x + 1, 30, 2, CONCRETE)
    m.fill(34, 19, 1, 38, 25, 2, BRICK)
    m.fill(34, 1, 5, 38, d - 1, 5, WOOD)  # the walkway across, stairs at both ends
    m.stairs(29, 1, 1, 5, 1, 0, 3, WOOD)
    m.stairs(43, d - 3, 1, 5, -1, 0, 3, WOOD)
    for y in range(4, d - 3, 4):
        m.set(34, y, 6, WOOD)
        m.set(38, y, 6, WOOD)
    for x, y in ((16, 10), (17, 11), (55, 32), (56, 33), (33, 12), (39, 32)):
        m.set(x, y, 1, DRUM_RED if x < 36 else DRUM_BLUE)
    for x, y in ((16, 30), (56, 13), (25, 21), (47, 23)):
        m.set(x, y, 1, WOODBOX)
        m.set(x + 1, y, 1, WOODBOX)
        m.set(x, y, 2, WOODBOX)
    for y in range(8, d - 4, 4):
        m.spawn(4, y, 1)
        m.spawn(w - 4, y, 1)
    m.save("warehouse")


def house(m, rng, x, y, w, d, wall, floor, roof, side):
    """a furnished house: two rooms below, one above; side: where its door is, 1 towards +y, -1 towards -y"""
    m.fill(x, y, 0, x + w, y + d, 0, floor)
    m.walls(x, y, 1, x + w, y + d, 9, wall)
    m.fill(x + 1, y + 1, 5, x + w - 1, y + d - 1, 5, floor)
    m.fill(x, y, 10, x + w, y + d, 10, roof)
    front = y + d if side > 0 else y
    m.door(x + 3, front, 1, True, 2, 3)
    for z in (2, 7):  # windows
        for wx in range(x + 7, x + w - 1, 4):
            m.fill(wx, front, z, wx + 1, front, z + 1, 0)
        m.fill(x, y + d // 2, z, x, y + d // 2 + 1, z + 1, 0)
        m.fill(x + w, y + d // 2, z, x + w, y + d // 2 + 1, z + 1, 0)
    mid = x + w // 2 + 1  # the wall between the rooms
    m.fill(mid, y + 1, 1, mid, y + d - 1, 4, wall)
    m.door(mid, y + d // 2, 1, False, 2, 3)
    back = y + 1 if side > 0 else y + d - 1
    m.fill(x + w - 7, back, 5, x + w - 2, back + side, 5, 0)  # the stairs' hole
    for i in range(5):
        for s in (0, side):
            m.fill(x + w - 7 + i, back + s, 1, x + w - 7 + i, back + s, 1 + i, floor)
    rooms = [(x + 1, y + 1, 1, mid - 1, y + d - 1), (mid + 1, y + 1, 1, x + w - 1, y + d - 1), (x + 1, y + 1, 6, x + w - 1, y + d - 1)]
    for x0, y0, z, x1, y1 in rooms:
        m.set((x0 + x1) // 2, (y0 + y1) // 2, z + 3, LAMP)
        spots = [(px, py) for px in range(x0, x1 + 1) for py in range(y0, y1 + 1) if px in (x0, x1) or py in (y0, y1)]
        rng.shuffle(spots)
        left = 7
        for px, py in spots:
            # not on the stairs, nor in a doorway, nor where a window's bottom would be closed
            if left == 0 or (abs(py - back) <= 2 and px >= x + w - 9) or (abs(py - front) <= 2 and px <= x + 6) or (abs(px - mid) <= 2 and abs(py - y - d // 2) <= 3):
                continue
            if any((px + a, py + b, z) in m.b for a in (-1, 0, 1) for b in (-1, 0, 1) if x0 <= px + a <= x1 and y0 <= py + b <= y1) or (px, py, z - 1) not in m.b:
                continue
            m.set(px, py, z, rng.choice((CHAIR, TABLE, FLOWERPOT, TRASH, DESK, CABINET, SINK, TOILET, OAKBOX, GLOBE, FRIDGE, TALL_CABINET, LOCKER, ARCADE)))
            left -= 1


def town():
    """A street of furnished houses: hiding places for Prop Hunt, or a story."""
    m, rng = Map(), random.Random(7)
    w, d = 78, 62
    m.fill(0, 0, 0, w, d, 0, GRASS)
    m.fill(0, 26, 0, w, 36, 0, ASPHALT)
    m.fill(0, 24, 0, w, 25, 0, TILE)
    m.fill(0, 37, 0, w, 38, 0, TILE)
    m.walls(0, 0, 1, w, d, 4, STONE)
    walls = [(PLASTER, WOOD, BRICK), (BEIGE, TILE, DARK), (BRICK, WOOD, DARK), (WHITE, WOOD, BRICK), (SANDSTONE, TILE, BRICK), (PALE, WOOD, DARK)]
    for i, (wall, floor, roof) in enumerate(walls):
        house(m, rng, 5 + i % 3 * 25, 6 if i < 3 else 41, 17, 15, wall, floor, roof, 1 if i < 3 else -1)
    for x in range(4, w, 12):
        m.set(x, 25, 1, rng.choice((TRASH, FLOWERPOT, PHONE, CASH)))
        m.set(x + 5, 37, 1, rng.choice((TRASH, FLOWERPOT, OAKBOX, PHONE)))
    for x, y in ((24, 12), (25, 13), (49, 10), (24, 50), (50, 52), (51, 47), (3, 20), (74, 43)):
        m.set(x, y, 1, rng.choice((TIRE, MARKETBOX, WOODBOX, STRAW, DRUM_BLUE)))
    for x in range(10, w - 5, 8):
        m.spawn(x, 31, 1)
    m.save("town")


def fortress():
    """A walled hill with one way up and a tower: a last stand against zombies."""
    m, w = Map(), 80
    m.fill(0, 0, 0, w, w, 0, GRASS)
    m.walls(0, 0, 1, w, w, 8, ROCK)
    for h in range(1, 6):  # the hill: too steep but for the ramp
        m.fill(24, 24, h, 56, 56, h, DIRT if h < 5 else STONE_FLOOR)
    m.stairs(38, 18, 1, 6, 0, 1, 5, STONE)
    m.walls(24, 24, 6, 56, 56, 8, STONE)
    for x in range(24, 57, 2):  # battlements
        for y in (24, 56):
            m.set(x, y, 9, STONE)
            m.set(y, x, 9, STONE)
    m.fill(38, 24, 6, 42, 24, 9, 0)  # the gate
    for a in (26, 53):  # a step behind the walls to shoot over them
        m.fill(a, 26, 6, a + 1, 54, 6, WOOD)
    m.fill(26, 53, 6, 54, 54, 6, WOOD)
    m.fill(36, 36, 6, 44, 44, 11, STONE)  # the tower, its stairs inside
    m.fill(37, 37, 6, 43, 43, 11, 0)
    m.door(39, 36, 6, True, 3, 3)
    m.stairs(37, 42, 6, 6, 1, 0, 2, WOOD)
    m.fill(36, 36, 12, 44, 41, 12, WOOD)
    m.fill(43, 41, 12, 44, 44, 12, WOOD)
    m.fill(42, 42, 12, 42, 43, 12, 0)
    m.walls(36, 36, 13, 44, 44, 13, STONE)
    rng = random.Random(3)
    for _ in range(40):  # rocks and straw around the hill
        x, y = rng.randrange(4, w - 4), rng.randrange(4, w - 4)
        if 20 <= x <= 60 and 12 <= y <= 60:
            continue
        h = rng.randrange(1, 4)
        m.fill(x, y, 1, x + 1, y + 1, h, ROCK if rng.random() < 0.7 else STONE)
    for x, y in ((29, 30), (30, 30), (50, 32), (29, 48), (51, 49)):
        m.set(x, y, 6, OAKBOX)
    for i in range(8):
        m.spawn(30 + i * 3, 33, 6)
        m.spawn(6 + i * 9, 8, 1)
    m.save("fortress")


def escape():
    """Rooms one after another, each with its own obstacle, up to a roof: an escape or a story with doors and buttons to add."""
    m = Map()
    n, size, high = 6, 18, 8
    blocks = [CONCRETE, BRICK, SANDSTONE, METAL, STONE, GREY_WALL]
    for r in range(n):
        x, wall = r * size, blocks[r]
        m.fill(x, 0, 0, x + size, 20, 0, TILE if r % 2 else DARK)
        m.walls(x, 0, 1, x + size, 20, high, wall)
        m.fill(x, 0, high + 1, x + size, 20, high + 1, wall)
        m.set(x + size // 2, 10, high, LAMP)
        m.set(x + size // 2, 4, high, LAMP)
    for r in range(1, n):
        m.door(r * size, 3 if r % 2 else 14, 1, False, 3, 4)
    # 2: boxes to climb over
    m.fill(size + 8, 1, 1, size + 9, 19, 2, WOODBOX)
    m.fill(size + 6, 9, 1, size + 7, 11, 1, WOODBOX)
    m.fill(size + 10, 9, 1, size + 11, 11, 1, WOODBOX)
    # 3: a maze of walls
    for i in range(4):
        x = 2 * size + 3 + i * 4
        m.fill(x, 1, 1, x, 19, 4, SAND_FLOOR)
        m.door(x, 16 if i % 2 else 2, 1, False, 3, 4)
    # 4: pillars
    for px in range(3 * size + 3, 4 * size, 4):
        for py in range(3, 20, 4):
            m.fill(px, py, 1, px, py, high, METAL)
    # 5: a balcony
    x = 4 * size
    m.fill(x + 8, 1, 4, x + 16, 19, 4, WOOD)
    m.stairs(x + 4, 16, 1, 4, 1, 0, 3, WOOD)
    # 6: the way up to the roof
    x = 5 * size
    m.stairs(x + 5, 1, 1, 9, 1, 0, 3, STONE)
    m.fill(x + 8, 1, high + 1, x + 13, 3, high + 1, 0)
    m.walls(x, 0, high + 2, x + size, 20, high + 2, STONE)
    for i in range(5):
        m.spawn(3 + i * 2, 5, 1)
        m.spawn(3 + i * 2, 8, 1)
    m.save("escape")


def jumps():
    """Platforms over a pit, harder and harder: jump maps."""
    m = Map()
    colors = [GREEN, YELLOW, BLUE, RED]
    m.fill(0, 0, 0, 100, 24, 0, DARK)
    m.walls(0, 0, 1, 100, 24, 20, GREY_WALL)
    m.fill(1, 1, 1, 10, 23, 8, CONCRETE)  # the start
    m.stairs(22, 1, 1, 9, -1, 0, 3, CONCRETE)  # back up for who falls: ends at the start's height
    m.fill(11, 1, 1, 13, 3, 8, CONCRETE)
    x, y, z = 11, 12, 8
    rng = random.Random(11)
    step = 0
    while x < 84:
        size = max(1, 4 - step // 4)
        gap = 2 + (step % 3 == 2)
        x += gap
        y = min(19, max(5, y + rng.choice((-2, -1, 0, 1, 2))))
        z += rng.choice((0, 1)) if z < 14 else rng.choice((-1, 0))
        m.fill(x, y, z, x + size - 1, y + size - 1, z, colors[min(3, step // 4)])
        x += size
        step += 1
    m.fill(x + 1, 1, z, 99, 23, z, WOOD)  # the end
    m.fill(96, 11, z + 1, 97, 13, z + 1, YELLOW)
    for i in range(8):
        m.spawn(3 + i % 4 * 2, 8 + i // 4 * 6, 9)
    m.save("jumps")


def maze():
    """A maze with two open squares: hide and seek, or a chase."""
    m, rng, n, cell = Map(), random.Random(5), 13, 5
    w = n * cell
    m.fill(0, 0, 0, w, w, 0, SAND)
    m.fill(0, 0, 1, w, w, 4, SANDSTONE)
    seen, stack = {(0, 0)}, [(0, 0)]

    def carve(a, b):
        x0, x1 = sorted((a[0], b[0]))
        y0, y1 = sorted((a[1], b[1]))
        m.fill(x0 * cell + 1, y0 * cell + 1, 1, x1 * cell + cell - 1, y1 * cell + cell - 1, 4, 0)

    while stack:
        x, y = stack[-1]
        ways = [(x + a, y + b) for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)) if 0 <= x + a < n and 0 <= y + b < n and (x + a, y + b) not in seen]
        if not ways:
            stack.pop()
            continue
        to = rng.choice(ways)
        carve((x, y), to)
        seen.add(to)
        stack.append(to)
    for _ in range(22):  # more than one way around
        x, y = rng.randrange(n - 1), rng.randrange(n)
        carve((x, y), (x + 1, y))
        carve((y, x), (y, x + 1))
    for x, y in ((2, 2), (8, 8)):
        m.fill(x * cell + 1, y * cell + 1, 1, (x + 3) * cell - 1, (y + 3) * cell - 1, 4, 0)
        for i in range(4):
            m.spawn(x * cell + 3 + i * 3, y * cell + 4, 1)
            m.spawn(x * cell + 3 + i * 3, y * cell + 9, 1)
    for _ in range(26):
        x, y = rng.randrange(n) * cell + 1, rng.randrange(n) * cell + 1
        if (x, y, 1) not in m.b:
            m.set(x, y, 1, rng.choice((DRUM_RED, OAKBOX, STRAW, FLOWERPOT, MARKETBOX)))
    m.save("maze")


def tx_check(m, start, least=12):
    """Scenario TX: everything can be walked to from the start, and there are enough nests (the mode wants 10 for a prize)"""
    solid = {at for at, block in m.b.items() if block not in (SPAWN, EMPTY_TOP, ASHES, RUBBLE, LAMP)}
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for at in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if at not in seen and at + (0,) in m.b and at + (1,) not in solid and at + (2,) not in solid:
                seen.add(at)
                todo.append(at)
    places = {}
    for (x, y, z), block in m.b.items():
        if block in (NEST, SHOP, MINISHOP, GACHA, SPECIALIST, SPAWN):
            assert any((x + a, y + b) in seen for a in range(-2, 3) for b in range(-2, 3)), (block, x, y)
            places[block] = places.get(block, 0) + 1
    assert places[NEST] >= least and len(places) == 6, places
    print(f"  {places[NEST]} nests, {len(seen)} blocks of open ground")


def tx_city():
    """Scenario TX (four players against monsters): the streets of a burnt city, nests in its houses and crossings."""
    m, rng = Map(), random.Random(53)
    w, d = 120, 86
    m.fill(0, 0, 0, w, d, 0, 1755)
    m.walls(0, 0, 1, w, d, 9, 1761)
    blocks = [(8 + i * 28, 8 + j * 27) for j in range(3) for i in range(4)]
    walls, floors = (1762, 1763, 1766, 1767, 1770, 1771), (1753, 1756, 1757, 1758)
    for n, (x, y) in enumerate(blocks):
        m.fill(x - 1, y - 1, 0, x + 17, y + 15, 0, 1754)  # the pavement
        if n == 0:
            continue  # the square where they start
        wall = walls[n % len(walls)]
        if n in (2, 9):  # ruins: low walls, open to the sky
            m.walls(x, y, 1, x + 16, y + 14, 2, wall)
            for at in range(x + 1, x + 16, 5):
                m.fill(at, y, 2, at + 1, y, 3, wall)
        else:
            m.walls(x, y, 1, x + 16, y + 14, 8, wall)
            m.fill(x, y, 9, x + 16, y + 14, 9, 1760)
            for wx in range(x + 2, x + 14, 5):  # broken windows upstairs
                m.fill(wx, y, 6, wx + 1, y, 7, 0)
                m.fill(wx, y + 14, 6, wx + 1, y + 14, 7, 0)
            for lx, ly in ((x + 4, y + 4), (x + 12, y + 10)):
                m.set(lx, ly, 8, LAMP)
        m.fill(x + 1, y + 1, 0, x + 15, y + 13, 0, floors[n % len(floors)])
        m.door(x + 7, y, 1, True, 3, 4)
        m.door(x + 7, y + 14, 1, True, 3, 4)
        m.door(x if n % 4 else x + 16, y + 6, 1, False, 3, 4)
        m.prop(x + 8, y + 7, 1, NEST)
        m.prop(x + 2, y + 2, 1, rng.choice((DRUM, GASBOX, LONG_DESK)))
        m.prop(x + 12, y + 11, 1, rng.choice((DRUM, GASBOX, LONG_DESK)))
        m.prop(x + 2, y + 10, 1, rng.choice((ASHES, RUBBLE)))
    for x, y in ((57, 29), (86, 56), (30, 56)):  # nests at the crossings
        m.prop(x, y, 1, NEST)
    for x, y, what in ((42, 2, CAR), (70, 27, BUS), (98, 30, CAR), (14, 55, CAR), (60, 82, CAR), (30, 40, MOTORBIKE),
                       (112, 20, CAR), (112, 60, MOTORBIKE), (88, 2, BROKEN_WALL), (2, 45, BROKEN_WALL), (100, 82, BROKEN_WALL)):
        m.prop(x, y, 1, what)
    for x, y in ((4, 30), (29, 4), (57, 4), (85, 24), (116, 4), (116, 82), (4, 82), (57, 82), (85, 80)):
        m.prop(x, y, 1, BURNT_TREE)
    x, y = blocks[0]
    m.prop(x + 2, y, 1, SHOP)
    m.prop(x + 6, y, 1, MINISHOP)
    m.prop(x + 11, y, 1, GACHA)
    m.prop(x + 15, y, 1, SPECIALIST)
    for i in range(4):
        m.spawn(x + 4 + i * 3, y + 7, 1)
    tx_check(m, (x + 4, y + 6))
    m.save("tx_city", 53, 4)


def tx_lab():
    """Scenario TX: the rooms of an underground laboratory, one after another, a nest in each."""
    m, rng = Map(), random.Random(11)
    cols, rows, rw, rd = 4, 4, 24, 20
    w, d = cols * rw, rows * rd
    m.fill(0, 0, 0, w, d, 0, TILE)
    m.walls(0, 0, 1, w, d, 6, METAL)
    m.fill(0, 0, 7, w, d, 7, CONCRETE)
    for i in range(1, cols):
        m.fill(i * rw, 1, 1, i * rw, d - 1, 6, METAL)
    for j in range(1, rows):
        m.fill(1, j * rd, 1, w - 1, j * rd, 6, METAL)
    for j in range(rows):
        for i in range(cols - 1):
            m.door((i + 1) * rw, j * rd + 8, 1, False, 4, 4)
    for j in range(rows - 1):  # the ways between rows: two, at the ends in turn, so there's a round to make
        for i in ((0, 3) if j % 2 else (1, 3)):
            m.door(i * rw + 10, (j + 1) * rd, 1, True, 4, 4)
    floors = (1753, 1756, 1757, 1758, 1759, TILE)
    for j in range(rows):
        for i in range(cols):
            x, y = i * rw, j * rd
            m.fill(x + 2, y + 2, 0, x + rw - 2, y + rd - 2, 0, floors[(i + j * 3) % len(floors)])
            for lx, ly in ((x + 6, y + 5), (x + 18, y + 5), (x + 6, y + 15), (x + 18, y + 15)):
                m.set(lx, ly, 6, LAMP)
            if (i, j) == (0, 0):
                m.prop(x + 4, y + 1, 1, SHOP)
                m.prop(x + 8, y + 1, 1, MINISHOP)
                m.prop(x + 13, y + 1, 1, GACHA)
                m.prop(x + 19, y + 1, 1, SPECIALIST)
                for s in range(4):
                    m.spawn(x + 6 + s * 3, y + 10, 1)
                continue
            m.prop(x + 11, y + 9, 1, NEST)
            for px, py in ((x + 3, y + 3), (x + 18, y + 3), (x + 3, y + 16), (x + 18, y + 16)):
                m.prop(px, py, 1, rng.choice((DRUM, GASBOX, LONG_DESK, LONG_DESK)))
            if (i + j) % 3 == 0:  # pillars
                for px in (x + 6, x + 17):
                    m.fill(px, y + 7, 1, px, y + 7, 5, CONCRETE)
                    m.fill(px, y + 13, 1, px, y + 13, 5, CONCRETE)
    tx_check(m, (6, 9))
    m.save("tx_lab", 53, 4)


# the samples of another mode than Studio's free one (39): {sample: (mode, players)}
MODES = {"tx_city": (53, 4), "tx_lab": (53, 4)}
TITLES = [("empty", "flat", "Flat map"), ("warehouse", "warehouse", "Warehouse"), ("town", "town", "Town"), ("fortress", "fortress", "Fortress"),
          ("escape", "escape", "Escape"), ("maze", "maze", "Maze"), ("jumps", "jumps", "Jumps"),
          ("tx_city", "tx_city", "Burnt City"), ("tx_lab", "tx_lab", "Underground Lab")]


def main():
    for make in (warehouse, town, fortress, escape, maze, jumps, tx_city, tx_lab):
        make()
    rows = [json.dumps({"id": f"tmpl_{i}", "title": t, "resource_id": f"tmpl_{r}", "resource_mode": MODES.get(i, (39, 16))[0],
                        "resource_max_player": MODES.get(i, (39, 16))[1],
                        "creator_nickname": "Studio"}).replace("{", "{ ").replace("}", " }") for i, r, t in TITLES]
    (STUDIO / "templates.json").write_text('{\n\t"templates": [\n\t\t' + ",\n\t\t".join(rows) + "\n\t]\n}\n", encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
