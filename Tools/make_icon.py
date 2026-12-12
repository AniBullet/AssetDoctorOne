# Generates the plugin's icons from one geometry: a cube (an asset) seen from the front, with a first-aid cross on its front face.
#   AssetDoctorOne/Resources/Icon128.png         colour, for the Plugins browser
#   AssetDoctorOne/Resources/Icons/Glyph.svg     one colour on a 16 px grid, for menus and the tab
#   AssetDoctorOne/Resources/Icons/Toolbar.svg   one colour on a 20 px grid, for the level editor toolbar
#
# The one-colour glyphs follow the engine's own toolbar icons (Engine/Content/Editor/Slate/Starship/MainToolbar): white shapes
# that fill the whole grid, edges on whole pixels, the main shape solid and the secondary ones at 50 % opacity, 1 px gaps.
# Slate tints them like the engine's icons. The front face is square-on, so the cross keeps straight, pixel-sharp edges even
# at 16 px; an isometric face would slant it into a blur.
#
# Colours follow the safety-colour convention (ISO 3864 / ISO 7010): green with a white cross means first aid / safe condition,
# not danger or warning. Adjacent regions keep a WCAG contrast of at least 1.5:1 (faces) and 3:1 (cross on its face); the
# script checks that and fails otherwise.
#
#   python Tools/make_icon.py          (needs Pillow)

import pathlib
import sys

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent / "AssetDoctorOne" / "Resources"

TOP = (0x8D, 0xF0, 0xB4)
FRONT = (0x17, 0xA6, 0x53)
SIDE = (0x0C, 0x6E, 0x36)
CROSS = (0xFF, 0xFF, 0xFF)

# Per grid size, in whole pixels: the cube's depth (how far the top and side reach past the front face),
# and the cross's bar thickness and inset from the front face's edge.
GRIDS = {
    16: {"depth": 4, "bar": 2, "inset": 2},
    20: {"depth": 5, "bar": 3, "inset": 2.5},
}


def geometry(size, gap):
    """Faces and cross on a size x size grid. gap: space between the faces (the glyph has 1, the colour icon 0)."""
    g = GRIDS[size]
    depth = g["depth"]
    front_size = size - depth
    front = [(0, depth), (front_size, depth), (front_size, size), (0, size)]
    slant = depth - gap  # top and side lean at 45 degrees, like the engine's Place Actors cube
    top = [(gap / 2, slant), (slant + gap / 2, 0), (size, 0), (size - slant, slant)]
    side = [(front_size + gap, depth), (size, gap), (size, size - slant), (front_size + gap, size)]
    # The cross: centred on the front face, arms reaching to the inset.
    cx, cy = front_size / 2, depth + front_size / 2
    arm = front_size / 2 - g["inset"]
    bar = g["bar"] / 2
    cross = [
        (cx - bar, cy - arm), (cx + bar, cy - arm), (cx + bar, cy - bar), (cx + arm, cy - bar),
        (cx + arm, cy + bar), (cx + bar, cy + bar), (cx + bar, cy + arm), (cx - bar, cy + arm),
        (cx - bar, cy + bar), (cx - arm, cy + bar), (cx - arm, cy - bar), (cx - bar, cy - bar),
    ]
    return {"top": top, "front": front, "side": side}, cross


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


def write_png(path, size=128, margin=6, supersample=8):
    big = size * supersample
    faces, cross = geometry(20, 0)
    scale = (size - 2 * margin) * supersample / 20
    offset = margin * supersample

    def px(points):
        return [(offset + x * scale, offset + y * scale) for x, y in points]

    img = Image.new("RGBA", (big, big), (0, 0, 0, 0))
    draw = ImageDraw.Draw(img)
    for name, colour in (("top", TOP), ("front", FRONT), ("side", SIDE)):
        draw.polygon(px(faces[name]), fill=colour + (255,))
    draw.polygon(px(cross), fill=CROSS + (255,))
    img.resize((size, size), Image.LANCZOS).save(path)


def write_svg(path, size):
    faces, cross = geometry(size, 1)

    def d(points):
        return "M" + " L".join(f"{x:g} {y:g}" for x, y in points) + " Z"

    # The cross is a hole in the solid front face (evenodd); top and side are the secondary shapes at half opacity.
    svg = (
        f'<svg width="{size}" height="{size}" viewBox="0 0 {size} {size}" fill="none" xmlns="http://www.w3.org/2000/svg">\n'
        f'<path fill-rule="evenodd" clip-rule="evenodd" d="{d(faces["front"])} {d(cross)}" fill="white"/>\n'
        f'<path opacity="0.5" d="{d(faces["top"])}" fill="white"/>\n'
        f'<path opacity="0.5" d="{d(faces["side"])}" fill="white"/>\n'
        "</svg>\n"
    )
    path.write_text(svg, encoding="utf-8")


def main():
    print("Contrast:")
    check_contrast()
    (ROOT / "Icons").mkdir(parents=True, exist_ok=True)
    write_png(ROOT / "Icon128.png")
    write_svg(ROOT / "Icons" / "Glyph.svg", 16)
    write_svg(ROOT / "Icons" / "Toolbar.svg", 20)
    print(f"Wrote {ROOT / 'Icon128.png'}, {ROOT / 'Icons' / 'Glyph.svg'} and {ROOT / 'Icons' / 'Toolbar.svg'}")


if __name__ == "__main__":
    main()
