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

def trackpad(g, x0, y0, x1, y1):
    """As on the iBook: a little wider than tall, rounded (more at the bottom), and cut just past the
    middle into the touch area above and the button below."""
    pts = rect(x0, y0, x1, y1) - {(x0, y0), (x1, y0), (x0, y1), (x1, y1)}
    if x1 - x0 > 8:
        pts -= {(x0 + 1, y1), (x1 - 1, y1), (x0, y1 - 1), (x1, y1 - 1)}
    g.put({q for q in shift(pts, 1, 1) if q not in pts}, G8)     # drop shadow
    g.shape(pts, GE, K, W, GD)
    cut = y0 + int((y1 - y0) * 0.55 + 0.5)
    g.put(rect(x0 + 1, cut, x1 - 1, cut), K)
    g.put(rect(x0 + 1, cut + 1, x1 - 2, cut + 1), W)

def driver(n):
    """The system's extension icon: a square with a dovetail cut out of its left side and the matching
    tab on its right. The trackpad sits on it."""
    g = Icon(n)
    if n == 32:
        body = rect(0, 0, 28, 31)
        socket = rect(0, 12, 2, 21) | {(2, 11), (2, 22), (3, 11), (3, 22)} | rect(3, 12, 3, 21)
        tab = rect(29, 12, 31, 21) | {(30, 11), (31, 11), (30, 22), (31, 22)}
        g.shape((body - socket) | tab, GD, K, W, GA)
        trackpad(g, 7, 8, 23, 22)
    else:
        body = rect(0, 0, 13, 15)
        socket = rect(0, 6, 1, 9) | {(1, 5), (1, 10)}
        tab = rect(14, 6, 15, 9) | {(15, 5), (15, 10)}
        g.shape((body - socket) | tab, GD, K, W)
        trackpad(g, 3, 3, 11, 12)
    return g.p

def panel(n):
    """The system's control panel icon: a square with a strip along the bottom holding a slider."""
    g = Icon(n)
    if n == 32:
        g.shape(rect(1, 0, 30, 31), GD, K, W, GA)
        g.put(rect(2, 23, 29, 23), K)                             # the line above the strip
        g.put(rect(2, 24, 29, 24), W)
        for x0, x1 in ((3, 14), (18, 28)):                        # the track, either side of the knob
            g.put(rect(x0, 26, x1, 28), G5)
            g.put(rect(x0 + 1, 27, x1 - 1, 27), GA)
        g.put(rect(17, 25, 17, 30), K)                            # the L shaped knob
        g.put(rect(14, 29, 16, 30), K)
        g.put(rect(16, 26, 16, 28), W)
        trackpad(g, 7, 3, 23, 18)
    else:
        g.shape(rect(0, 0, 15, 15), GD, K, W)
        g.put(rect(1, 11, 14, 11), K)
        g.put(rect(2, 13, 6, 13), G5); g.put(rect(10, 13, 13, 13), G5)
        g.put(rect(8, 12, 8, 14), K); g.put([(7, 14)], K)
        trackpad(g, 4, 2, 11, 8)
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
