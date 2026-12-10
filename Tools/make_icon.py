# Generates the plugin's icons from one geometry: an isometric cube (an asset) with a first-aid cross on its front face.
#   AssetDoctorOne/Resources/Icon128.png        colour, for the Plugins browser
#   AssetDoctorOne/Resources/Icons/Glyph.svg    one colour, for menus and the tab; Slate tints it like the engine's own icons
#
# Colours follow the safety-colour convention (ISO 3864 / ISO 7010): green with a white cross means first aid / safe condition,
# not danger or warning. Adjacent regions keep a WCAG contrast of at least 1.5:1 (faces) and 3:1 (cross on its face); the
# script checks that and fails otherwise.
#
#   python Tools/make_icon.py          (needs Pillow)

import math
import pathlib
import sys

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent / "AssetDoctorOne" / "Resources"

TOP = (0x8D, 0xF0, 0xB4)
FRONT = (0x17, 0xA6, 0x53)
SIDE = (0x0C, 0x6E, 0x36)
CROSS = (0xFF, 0xFF, 0xFF)

RADIUS = 0.47       # cube corner to centre, as a share of the icon size
ARM = 0.36          # cross arm, share of RADIUS
BAR = 0.19          # cross bar thickness, share of RADIUS
GLYPH_GAP = 0.055   # gap between faces in the one-colour glyph, share of the icon size


def cube(size):
    c = size / 2
    r = size * RADIUS
    h, w = r * 0.5, r * math.cos(math.radians(30))
    p = {
        "T": (c, c - r), "TR": (c + w, c - h), "C": (c, c), "TL": (c - w, c - h),
        "BL": (c - w, c + h), "B": (c, c + r), "BR": (c + w, c + h),
    }
    faces = {
        "top": [p["T"], p["TR"], p["C"], p["TL"]],
        "front": [p["TL"], p["C"], p["B"], p["BL"]],
        "side": [p["C"], p["TR"], p["BR"], p["B"]],
    }
    # Cross on the front face: its vertical bar stays vertical, the horizontal one follows the face's slope.
    fx, fy = (p["TL"][0] + p["B"][0]) / 2, (p["TL"][1] + p["B"][1]) / 2
    ux, uy = w / r, 0.5
    arm, bar = r * ARM, r * BAR

    def at(a, b):
        return (fx + ux * a, fy + uy * a + b)

    cross = [
        at(-bar / 2, -arm), at(bar / 2, -arm), at(bar / 2, -bar / 2), at(arm, -bar / 2),
        at(arm, bar / 2), at(bar / 2, bar / 2), at(bar / 2, arm), at(-bar / 2, arm),
        at(-bar / 2, bar / 2), at(-arm, bar / 2), at(-arm, -bar / 2), at(-bar / 2, -bar / 2),
    ]
    return faces, cross


def inset(poly, d):
    """Moves every edge of a convex polygon inward by d."""
    n = len(poly)
    area = sum(poly[i][0] * poly[(i + 1) % n][1] - poly[(i + 1) % n][0] * poly[i][1] for i in range(n))
    sign = 1 if area > 0 else -1
    lines = []
    for i in range(n):
        (x1, y1), (x2, y2) = poly[i], poly[(i + 1) % n]
        ex, ey = x2 - x1, y2 - y1
        length = math.hypot(ex, ey)
        nx, ny = -ey / length * sign, ex / length * sign
        lines.append(((x1 + nx * d, y1 + ny * d), (ex, ey)))
    out = []
    for i in range(n):
        (p1, d1), (p2, d2) = lines[i - 1], lines[i]
        det = d1[0] * d2[1] - d1[1] * d2[0]
        t = ((p2[0] - p1[0]) * d2[1] - (p2[1] - p1[1]) * d2[0]) / det
        out.append((p1[0] + d1[0] * t, p1[1] + d1[1] * t))
    return out


def luminance(c):
    def channel(v):
        v /= 255
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    return 0.2126 * channel(c[0]) + 0.7152 * channel(c[1]) + 0.0722 * channel(c[2])


def contrast(a, b):
    hi, lo = sorted((luminance(a), luminance(b)), reverse=True)
    return (hi + 0.05) / (lo + 0.05)


def check_contrast():
    pairs = [("top/front", TOP, FRONT, 1.5), ("front/side", FRONT, SIDE, 1.5), ("cross/front", CROSS, FRONT, 3.0)]
    failed = False
    for name, a, b, need in pairs:
        ratio = contrast(a, b)
        print(f"  {name:12s} {ratio:4.2f} (needs {need})")
        failed |= ratio < need
    if failed:
        sys.exit("Contrast too low; adjust the colours.")


def write_png(path, size=128, supersample=8):
    big = size * supersample
    faces, cross = cube(big)
    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    for name, colour in (("top", TOP), ("front", FRONT), ("side", SIDE)):
        draw.polygon(faces[name], fill=colour + (255,))
    draw.polygon(cross, fill=CROSS + (255,))
    img.resize((size, size), Image.LANCZOS).save(path)


def write_svg(path, size=16):
    faces, cross = cube(size)
    gap = size * GLYPH_GAP / 2

    def d(points):
        return "M" + " L".join(f"{x:.3f} {y:.3f}" for x, y in points) + " Z"

    top, front, side = (inset(faces[n], gap) for n in ("top", "front", "side"))
    # The cross is a hole in the front face (evenodd), so the glyph stays one colour.
    svg = (
        f'<svg width="{size}" height="{size}" viewBox="0 0 {size} {size}" fill="none" xmlns="http://www.w3.org/2000/svg">\n'
        f'<path d="{d(top)}" fill="white"/>\n'
        f'<path fill-rule="evenodd" clip-rule="evenodd" d="{d(front)} {d(cross)}" fill="white"/>\n'
        f'<path d="{d(side)}" fill="white"/>\n'
        "</svg>\n"
    )
    path.write_text(svg, encoding="utf-8")


def main():
    print("Contrast:")
    check_contrast()
    (ROOT / "Icons").mkdir(parents=True, exist_ok=True)
    write_png(ROOT / "Icon128.png")
    write_svg(ROOT / "Icons" / "Glyph.svg")
    print(f"Wrote {ROOT / 'Icon128.png'} and {ROOT / 'Icons' / 'Glyph.svg'}")


if __name__ == "__main__":
    main()
