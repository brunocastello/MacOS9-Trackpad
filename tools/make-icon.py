"""Draw the Finder icons of the driver (an extension: a puzzle piece) and of the control panel (the device
over a slider), and write them as Rez source (custom icon, ID -16455).
Usage: make-icon.py driver.r panel.r [preview.png] """
import struct, sys, zlib

# Mac OS 8-bit system palette: 6x6x6 cube (0 = white) then a gray ramp at 245..254.
GRAYS = {0xEE: 245, 0xDD: 246, 0xBB: 247, 0xAA: 248, 0x88: 249, 0x77: 250, 0x55: 251, 0x44: 252}
def index(rgb):
    r, g, b = rgb
    if r == g == b:
        if r == 255: return 0
        if r == 0: return 255
        if r in GRAYS: return GRAYS[r]
    return (5 - r // 51) * 36 + (5 - g // 51) * 6 + (5 - b // 51)

K, W = (0,) * 3, (255,) * 3
G4, G5, G7, G8, GA, GB, GD, GE = [(v,) * 3 for v in (0x44, 0x55, 0x77, 0x88, 0xAA, 0xBB, 0xDD, 0xEE)]
LAV, LAVL, LAVD, NAVY = (0x99, 0x99, 0xFF), (0xCC, 0xCC, 0xFF), (0x66, 0x66, 0xCC), (0x33, 0x33, 0x66)
SKIN, SKINL, SKIND, BROWN = (0xFF, 0xCC, 0x99), (0xFF, 0xCC, 0xCC), (0xCC, 0x99, 0x66), (0x66, 0x33, 0x00)

class Icon:
    def __init__(self, n):
        self.n, self.p = n, [[None] * n for _ in range(n)]
    def put(self, pts, colour):
        for x, y in pts:
            if 0 <= x < self.n and 0 <= y < self.n: self.p[y][x] = colour
    def shape(self, pts, fill, line, light=None, dark=None):
        """A filled outline with a lit upper left and a shaded lower right."""
        pts = set(pts)
        edge = {(x, y) for x, y in pts if any(q not in pts for q in ((x+1, y), (x-1, y), (x, y+1), (x, y-1)))}
        self.put(pts, fill)
        for x, y in pts - edge:
            if light and ((x-1, y) in edge or (x, y-1) in edge): self.put([(x, y)], light)
            if dark and ((x+1, y) in edge or (x, y+1) in edge): self.put([(x, y)], dark)
        self.put(edge, line)

def rect(x0, y0, x1, y1):
    return {(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1)}
def disc(cx, cy, r):
    return {(x, y) for x, y in rect(int(cx - r) - 1, int(cy - r) - 1, int(cx + r) + 1, int(cy + r) + 1)
            if (x - cx) ** 2 + (y - cy) ** 2 <= r * r}
def chamfer(x0, y0, x1, y1):
    return rect(x0, y0, x1, y1) - {(x0, y0), (x1, y0), (x0, y1), (x1, y1)}
def capsule(ax, ay, bx, by, r):
    out = set()
    for i in range(41):
        out |= disc(ax + (bx - ax) * i / 40.0, ay + (by - ay) * i / 40.0, r)
    return out
def shift(pts, dx, dy):
    return {(x + dx, y + dy) for x, y in pts}

def grey(v):
    return (v,) * 3

def ramp(g, pts, shades):
    """Shade an area from its upper left to its lower right."""
    lo = min(x + 2 * y for x, y in pts); hi = max(x + 2 * y for x, y in pts)
    for x, y in pts:
        g.put([(x, y)], grey(shades[min(len(shades) - 1, (x + 2 * y - lo) * len(shades) // (hi - lo + 1))]))

def trackpad(g, x0, y0, x1, y1):
    """The pad, recessed: shadow under the upper and left walls, light on the lower and right ones."""
    ramp(g, rect(x0, y0, x1, y1), (0xAA, 0xBB, 0xBB, 0xCC, 0xCC, 0xDD))
    g.put(rect(x0 + 1, y0, x1 - 1, y0), G5)
    g.put(rect(x0, y0 + 1, x0, y1 - 1), G7)
    g.put(rect(x0 + 1, y1, x1 - 1, y1), W)
    g.put(rect(x1, y0 + 1, x1, y1 - 1), GE)
    g.put([(x0, y0), (x1, y0), (x0, y1), (x1, y1)], grey(0x99))

def button(g, x0, y0, x1):
    """The single wide button, three rows high, its lower edge curved."""
    g.put(rect(x0, y0, x1, y0), G7)
    g.put(rect(x0, y0 + 1, x1, y0 + 1), W)
    g.put([(x0, y0 + 1), (x1, y0 + 1)], G8)
    g.put(rect(x0 + 1, y0 + 2, x1 - 1, y0 + 2), grey(0xCC))
    g.put([(x0 + 1, y0 + 2), (x1 - 1, y0 + 2)], G8)
    g.put(rect(x0 + 2, y0 + 3, x1 - 2, y0 + 3), G7)

# o outline, l light, s skin, d shade, n nail, h nail highlight; the tip is at the lower left
FINGER = (
    "...........oooo",
    ".........oollss",
    "........olllsss",
    "......oollssssd",
    ".....olllsssddo",
    "....ollsssdddo.",
    "...olssssddoo..",
    "..ollsssddo....",
    ".ohnnssddo.....",
    ".ohnnnsdo......",
    ".onnnsdo.......",
    "..onsdo........",
    "...ooo.........")
SKINS = {"o": BROWN, "l": SKINL, "s": SKIN, "d": SKIND, "n": (0xFF, 0x99, 0x99), "h": W}

def finger(g, left, top):
    for y, row in enumerate(FINGER):
        for x, c in enumerate(row):
            if c != ".": g.put([(left + x, top + y)], SKINS[c])

def driver(n):
    g = Icon(n)
    if n == 32:
        piece = (rect(3, 8, 24, 28) | disc(13.5, 6, 4.3) | disc(26, 18, 4.3)) - disc(3, 18, 3.4)
        g.shape(shift(piece, 0, 2), NAVY, K)                      # thickness
        g.shape(piece, LAV, K, LAVL, LAVD)
        g.shape(chamfer(8, 11, 22, 26), GE, NAVY, W, grey(0xCC))  # the palm rest
        trackpad(g, 10, 13, 20, 20)
        button(g, 11, 22, 19)
    else:
        piece = (rect(1, 4, 12, 14) | disc(6.5, 3, 2.3) | disc(13, 9, 2.3)) - disc(1, 9, 1.6)
        g.shape(piece, LAV, K, LAVL, LAVD)
        g.shape(rect(3, 5, 10, 13), GE, NAVY)
        trackpad(g, 4, 6, 9, 10)
        g.put(rect(4, 12, 9, 12), G7)
    return g.p

def panel(n):
    g = Icon(n)
    if n == 32:
        case = chamfer(1, 0, 30, 19)
        g.shape(chamfer(1, 3, 30, 21), grey(0xBB), G4)            # the front edge of the case
        g.shape(case, GE, G4, W, GD)
        for x in range(3, 29, 4):                                 # the last row of keys
            key = rect(x, 1, x + 2, 3)
            g.put(key, W); g.put(rect(x, 3, x + 2, 3), G8); g.put([(x + 2, 1), (x + 2, 2)], GB)
        g.put(rect(2, 4, 29, 4), grey(0xCC))
        trackpad(g, 8, 6, 22, 14)
        button(g, 9, 15, 21)
        g.put(rect(14, 20, 17, 20), G5)                           # the latch
        for x, y in ((15, 13), (16, 12), (17, 12), (18, 11), (19, 10)):
            g.put([(x, y)], G8)                                   # the finger's shadow
        finger(g, 15, 1)
        # the slider every control panel icon stands on
        g.shape(chamfer(2, 23, 29, 30), GD, K, W, GA)
        g.put(rect(5, 26, 26, 26), G5); g.put(rect(5, 27, 26, 27), W)
        for x in (7, 13, 19, 25): g.put([(x, 29)], G7)
        knob = rect(17, 22, 23, 27) | rect(18, 28, 22, 28) | rect(19, 29, 21, 29) | {(20, 30)}
        g.shape(knob, LAV, NAVY, LAVL, LAVD)
    else:
        g.shape(rect(0, 0, 14, 9), GE, G4, W)
        trackpad(g, 3, 2, 10, 6)
        g.put(rect(4, 8, 9, 8), G7)
        for x, y, c in ((15, 0, SKIND), (14, 0, SKIN), (13, 1, SKIN), (14, 1, SKIND), (12, 2, SKIN), (13, 2, SKIND),
                        (11, 3, SKIN), (12, 3, SKIND), (10, 4, SKIN), (11, 4, BROWN), (9, 4, BROWN), (10, 5, BROWN),
                        (13, 0, BROWN), (12, 1, BROWN), (11, 2, BROWN), (10, 3, BROWN), (15, 1, BROWN), (14, 2, BROWN),
                        (13, 3, BROWN), (12, 4, BROWN)):
            g.put([(x, y)], c)
        g.shape(rect(0, 11, 15, 15), GD, K)
        g.put(rect(2, 13, 13, 13), G5)
        g.shape(rect(8, 11, 11, 14) | {(9, 15), (10, 15)}, LAV, NAVY)
    return g.p

def bits(img, test):
    out = bytearray()
    for row in img:
        v = 0
        for px in row: v = v << 1 | (1 if test(px) else 0)
        out += v.to_bytes(len(row) // 8, "big")
    return bytes(out)

def resources(draw):
    for size, mono, colour in ((32, "ICN#", "icl8"), (16, "ics#", "ics8")):
        img = draw(size)
        dark = lambda p: p is not None and sum(p) < 420
        yield mono, bits(img, dark) + bits(img, lambda p: p is not None)
        yield colour, bytes(index(p) if p else 0 for row in img for p in row)

def rez(draw):
    out = ["/* Generated by tools/make-icon.py. */"]
    for kind, data in resources(draw):
        out.append("data '%s' (-16455) {" % kind)
        for i in range(0, len(data), 16): out.append('    $"%s"' % data[i:i + 16].hex().upper())
        out.append("};")
    return "\n".join(out) + "\n"

def png(path, pixels, w, h):
    raw = b"".join(b"\0" + bytes(c for x in range(w) for c in pixels[y][x]) for y in range(h))
    chunk = lambda t, d: struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    open(path, "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
                           + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))

if __name__ == "__main__":
    open(sys.argv[1], "w").write(rez(driver))
    open(sys.argv[2], "w").write(rez(panel))
    if len(sys.argv) > 3:
        # both at eight times the size (32 and 16), then at twice the size as on screen
        Wd, Ht = 112, 44
        canvas = [[(0xDD,) * 3] * Wd for _ in range(Ht)]
        for img, ox, oy in ((driver(32), 2, 2), (panel(32), 40, 2), (driver(16), 78, 2), (panel(16), 96, 2)):
            for y, row in enumerate(img):
                for x, p in enumerate(row):
                    if p: canvas[oy + y][ox + x] = p
        k = 9
        png(sys.argv[3], [[canvas[y // k][x // k] for x in range(Wd * k)] for y in range(Ht * k)], Wd * k, 36 * k)
