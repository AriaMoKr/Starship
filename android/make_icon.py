"""The app's own icon, made from the project's logo (64 x 64 large pixels): the same title and ships, but a sky from
blue to violet, Player 2's ship with orange wings, and "CO-OP". So it can't be taken for one of the other Starship apps.
    python make_icon.py logo.png ic_launcher.png"""
import sys
from PIL import Image

logo = Image.open(sys.argv[1]).convert("RGB").resize((64, 64), Image.NEAREST)
old = {(x, y): logo.getpixel((x, y)) for x in range(64) for y in range(64)}
near = lambda x, y: ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1))


def flood(start, inside):
    """All pixels that hang together with the first ones"""
    found, todo = set(), [p for p in start if inside(p)]
    while todo:
        p = todo.pop()
        if p not in found:
            found.add(p)
            todo += [n for n in near(*p) if n in old and n not in found and inside(n)]
    return found


# The sky is what is black and hangs together with the edge; the black in a cockpit isn't sky
sky = flood([p for p in old if 0 in p or 63 in p], lambda p: max(old[p]) < 26)
top, bottom = (14, 30, 92), (104, 34, 132)
new = {}
for (x, y), colour in old.items():
    step = round(y / 63 * 9) / 9
    new[x, y] = tuple(round(a + (b - a) * step) for a, b in zip(top, bottom)) if (x, y) in sky else colour

# Player 2's ship is the lower left one: its blue is orange
ship = flood([(20, 48)], lambda p: p not in sky and p[1] > 40)
for p in ship:
    r, g, b = old[p]
    if b > r + 12 and b > g + 12:
        new[p] = (min(255, b * 2 + 60), min(255, b + 30), 20)

# "CO-OP" like the title's letters, from orange to yellow
LETTERS = {
    "C": "011111 111111 111000 111000 111000 111000 111000 111111 011111",
    "O": "011110 111111 110011 110011 110011 110011 110011 111111 011110",
    "P": "111110 111111 110011 110011 111111 111110 110000 110000 110000",
    "-": "000 000 000 000 111 111 000 000 000",
}
cells, x0 = set(), 30
for letter in "CO-OP":
    rows = LETTERS[letter].split()
    cells |= {(x0 + i, 52 + j) for j, row in enumerate(rows) for i, bit in enumerate(row) if bit == "1"}
    x0 += len(rows[0]) + 1
for x, y in cells:
    for p in ((x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
        if p in new and p not in cells:
            new[p] = (60, 14, 20)
for x, y in cells:
    step = (y - 52) / 8
    new[x, y] = (255, round(110 + 120 * step), round(20 + 30 * step))

icon = Image.new("RGB", (64, 64))
for p, colour in new.items():
    icon.putpixel(p, colour)
icon.resize((512, 512), Image.NEAREST).save(sys.argv[2], optimize=True)
