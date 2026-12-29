"""The icon of the app for phones and tablets, made from the headset's (make_icon.py). Phones cut icons into circles or other shapes and move
two layers against each other. So the sky is one layer, title, ships and "CO-OP" are the other, and all of them sit further inside.
    python make_phone_icon.py app/src/main/res/drawable-nodpi/ic_launcher.png mobile/src/main/res/drawable-nodpi"""
import random
import sys
from PIL import Image

icon = Image.open(sys.argv[1]).convert("RGB").resize((64, 64), Image.NEAREST)
ALL, INSIDE = 120, 28  # large pixels: the whole layer, and where the old icon begins in it. A phone shows the middle 80

# The sky's colour in each row: what is there most often at both edges
rows = []
for y in range(64):
    edge = [icon.getpixel((x, y)) for x in (0, 1, 2, 3, 60, 61, 62, 63)]
    rows.append(max(set(edge), key=edge.count))


def sky(y):
    """Goes on above and below the old icon in the same steps"""
    if 0 <= y < 64:
        return rows[y]
    end, beyond = (rows[0], y // 4 * 4) if y < 0 else (rows[63], (y - 63) // 4 * 4)
    return tuple(max(0, min(255, round(c + (b - a) / 63 * beyond))) for c, a, b in zip(end, rows[0], rows[63]))


back = Image.new("RGB", (ALL, ALL))
front = Image.new("RGBA", (ALL, ALL), (0, 0, 0, 0))
for y in range(ALL):
    for x in range(ALL):
        back.putpixel((x, y), sky(y - INSIDE))
random.seed(7)
for _ in range(60):  # stars around the old icon
    x, y = random.randrange(ALL), random.randrange(ALL)
    if not (INSIDE - 1 <= x < INSIDE + 65 and INSIDE - 1 <= y < INSIDE + 65):
        back.putpixel((x, y), random.choice([(62, 62, 74), (70, 70, 78), (120, 120, 255)]))

SIGN = (29, 51, 63, 63)  # "CO-OP": it moves away from the corner
for moved in (False, True):
    for y in range(64):
        for x in range(64):
            colour = icon.getpixel((x, y))
            is_sign = SIGN[0] <= x < SIGN[2] and SIGN[1] <= y < SIGN[3]
            if colour != rows[y] and is_sign == moved:
                front.putpixel((x + INSIDE - 4 * moved, y + INSIDE - moved), colour + (255,))

for name, layer in (("back", back), ("front", front)):
    layer.resize((ALL * 4, ALL * 4), Image.NEAREST).save(f"{sys.argv[2]}/ic_launcher_{name}.png", optimize=True)
