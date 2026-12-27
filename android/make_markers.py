#!/usr/bin/env python3
"""Makes markers.pdf: four markers to print, for the live view on a tablet and pictures from outside (see README.md here).

  make_markers.py [markers.pdf]

Print them at their real size (US Letter; they fit on A4, too). They can lie flat on the table, under the miniature and also cut
out along the black square, or be folded to a small stand each. The headset and the tablet find them by themselves with their cameras. A few
percent larger or smaller don't matter: that's found out, too.

A marker is a black frame around 4 x 4 squares. MARKERS has them row by row, 1 is white. In all four the squares in the
middle meet like on a chess board: that point is found most exactly. They differ from each other, and from themselves when
they are turned, in at least 6 of the 16 squares.
"""
import itertools
import sys

MARKERS = None  # (found by find_markers, the same each time)


def turned(m):
    return tuple(m[4 * (3 - c) + r] for r in range(4) for c in range(4))


def find_markers():
    def all_ways(m):
        ways = [m]
        for _ in range(3):
            ways.append(turned(ways[-1]))
        return ways

    def apart(a, b):
        return sum(x != y for x, y in zip(a, b))

    good = []
    for bits in itertools.product((0, 1), repeat=12):
        b = list(bits)
        m = tuple(b[:4] + [b[4], 1, 0, b[5]] + [b[6], 0, 1, b[7]] + b[8:])
        ways = all_ways(m)
        # (not too bright or dark, and never the same when it's turned)
        if 7 <= sum(m) <= 9 and min(apart(m, w) for w in ways[1:]) >= 6:
            good.append((m, ways))
    best = []

    def search(chosen, rest):
        nonlocal best
        if len(chosen) > len(best):
            best = chosen
        if len(best) >= 4:
            return
        for i, (m, ways) in enumerate(rest):
            search(chosen + [m], [r for r in rest[i + 1:] if min(apart(m, w) for w in r[1]) >= 6])
            if len(best) >= 4:
                return

    search([], good)
    return best


def page(number, marker):
    """The sheet's drawing, in points (1/72 inch) from its lower left corner"""
    w, h = 612, 792
    front, floor = 4.7 * 72, 1.6 * 72  # the panel with the marker, the strip it stands on, and the rest goes up behind it
    size = 4.1 * 72
    left, low = (w - size) / 2 + 26, h - front + (front - size) / 2
    s = size / 6
    out = ["0 g", f"{left:.2f} {low:.2f} {size:.2f} {size:.2f} re f", "1 g"]
    for r in range(4):
        for c in range(4):
            if marker[4 * r + c]:  # (a hair larger, so that no line shows between two white squares)
                out.append(f"{left + (c + 1) * s - 0.1:.2f} {low + (4 - r) * s - 0.1:.2f} {s + 0.2:.2f} {s + 0.2:.2f} re f")

    def text(x, y, size, words, font="F1", gray=0.0):
        safe = words.replace("\\", "\\\\").replace("(", "\\(").replace(")", "\\)")
        out.append(f"BT {gray} g /{font} {size} Tf {x:.1f} {y:.1f} Td ({safe}) Tj ET")

    text(30, h - front + front / 2 - 30, 88, str(number), "F2")
    for y in (h - front, h - front - floor):
        out.append(f"0.6 G 0.8 w [6 5] 0 d 0 {y:.2f} m {w} {y:.2f} l S [] 0 d")
    text(40, h - front - 26, 12, "Fold away from you along both dashed lines.", gray=0.35)
    text(40, h - front - 44, 12, "This strip is the floor that the marker stands on: a coin or two on it keeps it in place.", gray=0.35)
    text(40, 24, 12, "Tape this edge to the upper edge of the marker's side, from behind.", gray=0.35)
    lines = [f"Marker {number} of 4 - for the live view of Star Fox in your room", "",
             "1.  Put the four on the table where the miniature is going to be, about half a meter apart: they",
             "     may lie under it. Flat is fine, also cut out along the black square. Or fold each sheet to a",
             "     stand with three sides, as it says above and below.",
             "2.  Look at them with the headset, from close by, and point the tablet at the table. Both find",
             "     them by themselves.",
             "3.  Don't move the markers after that. The tablet may be carried around."]
    for i, line in enumerate(lines):
        text(40, h - front - floor - 50 - 21 * i, 12 if i else 14, line, "F2" if i == 0 else "F1")
    return "\n".join(out).encode("latin-1")


def main():
    markers = find_markers()
    to = sys.argv[1] if len(sys.argv) > 1 else "markers.pdf"
    objects = [b"<< /Type /Catalog /Pages 2 0 R >>", None, b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
               b"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>"]
    kids = []
    for i, marker in enumerate(markers):
        content = page(i + 1, marker)
        objects.append(b"<< /Length %d >>\nstream\n%s\nendstream" % (len(content), content))
        objects.append(b"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >>"
                       b" /Contents %d 0 R >>" % len(objects))
        kids.append(b"%d 0 R" % len(objects))
    objects[1] = b"<< /Type /Pages /Count %d /Kids [%s] >>" % (len(kids), b" ".join(kids))
    data, at = b"%PDF-1.4\n", []
    for i, o in enumerate(objects):
        at.append(len(data))
        data += b"%d 0 obj\n%s\nendobj\n" % (i + 1, o)
    start = len(data)
    data += b"xref\n0 %d\n0000000000 65535 f \n" % (len(objects) + 1) + b"".join(b"%010d 00000 n \n" % a for a in at)
    data += b"trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n" % (len(objects) + 1, start)
    with open(to, "wb") as file:
        file.write(data)
    for i, m in enumerate(markers):
        print(i + 1, "".join(map(str, m)))
    print("Made:", to)


if __name__ == "__main__":
    main()
