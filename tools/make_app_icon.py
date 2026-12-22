#!/usr/bin/env python3
"""Generate the Phonometrica application icon: phonetic brackets around a waveform.

Writes, relative to the repository root:
  icons/phonometrica.svg   full-bleed master (Linux hicolor/scalable, start screen,
                           Qt window icon from 48 px up)
  icons/phonometrica-{16,24,32}.png  pixel-aligned small sizes for the Qt window icon
  icons/phonometrica.ico   Windows: 16-256 px (pixel-aligned variants at 16, 24, 32)
  icons/phonometrica.icns  macOS: 16-1024 px on the macOS icon grid (824 body, shadow)

The SVG master uses only paths and linear gradients so QtSvg (SVG Tiny 1.2) renders
it exactly. PNG rendering uses headless Chromium; the .ico is assembled by ImageMagick.

Usage: python3 tools/make_app_icon.py
"""
import math, os, shutil, struct, subprocess, sys, tempfile



def squircle(c, r, n=5.0, steps=192):
    pts = []
    for i in range(steps):
        t = 2 * math.pi * i / steps
        ct, st = math.cos(t), math.sin(t)
        x = c + r * math.copysign(abs(ct) ** (2 / n), ct)
        y = c + r * math.copysign(abs(st) ** (2 / n), st)
        pts.append(f"{x:.1f},{y:.1f}")
    return "M" + " L".join(pts) + "Z"


def bars_svg(xs_ws_hs, rx_frac):
    return "".join(f'<rect x="{x:g}" y="{256 - h / 2:g}" width="{w:g}" height="{h:g}" rx="{w * rx_frac:g}"/>'
                   for x, w, h in xs_ws_hs)


def mark(variant):
    """Brackets + bars in a 512 box. Pixel-grid variants keep 16/32 px renders crisp."""
    if variant == "px16":          # 1 px = 32 units
        t, top, bot, lx, rx, arm_l, arm_r = 32, 112, 400, 80, 432, 128, 384
        bars = [(160, 32, 192), (224, 64, 256), (320, 32, 128)]
        cap, join, rxf = "butt", "miter", 0.25
    elif variant == "px32":        # 1 px = 16 units
        t, top, bot, lx, rx, arm_l, arm_r = 32, 112, 400, 96, 416, 160, 352
        hs = [96, 192, 128, 224, 128]
        bars = [(144 + i * 48, 32, h) for i, h in enumerate(hs)]
        cap, join, rxf = "butt", "miter", 0.25
    else:
        t, top, bot, lx, rx = 34, 120, 392, 104, 408
        arm_l, arm_r = lx + 54, rx - 54
        hs = [56, 116, 176, 128, 204, 152, 92, 124, 60]
        w, gap = 16, 10
        x0 = 256 - (len(hs) * w + (len(hs) - 1) * gap) / 2
        bars = [(x0 + i * (w + gap), w, h) for i, h in enumerate(hs)]
        cap, join, rxf = "round", "round", 0.5
    d = f"M{arm_l},{top}H{lx}V{bot}H{arm_l}M{arm_r},{top}H{rx}V{bot}H{arm_r}"
    return (f'<path d="{d}" fill="none" stroke="url(#ice)" stroke-width="{t}" '
            f'stroke-linejoin="{join}" stroke-linecap="{cap}"/>\n'
            f'  <g fill="url(#amber)">{bars_svg(bars, rxf)}</g>')


DEFS = '''<linearGradient id="bg" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#262B33"/>
      <stop offset="1" stop-color="#0B0D10"/>
    </linearGradient>
    <linearGradient id="border" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#747E8E"/>
      <stop offset="1" stop-color="#4A5361"/>
    </linearGradient>
    <linearGradient id="ice" gradientUnits="userSpaceOnUse" x1="0" y1="100" x2="0" y2="412">
      <stop offset="0" stop-color="#F2F6FB"/>
      <stop offset="1" stop-color="#8DB4E2"/>
    </linearGradient>
    <linearGradient id="amber" gradientUnits="userSpaceOnUse" x1="0" y1="140" x2="0" y2="372">
      <stop offset="0" stop-color="#FFD08A"/>
      <stop offset="1" stop-color="#F59E0B"/>
    </linearGradient>'''


# Border width in the 512 box: about 1 px at the sizes each variant is used for.
BORDER = {"full": 8, "px16": 24, "px32": 16}


def body(width, attrs=""):
    """Dark squircle with a border that keeps its outline visible on dark themes.

    The border is the rim left between two filled shapes, so that none of it is
    clipped by the view box (QtSvg has no clipPath for an inner stroke).
    """
    return (f'<path d="{squircle(256, 256)}" fill="url(#border)"{attrs}/>\n'
            f'  <path d="{squircle(256, 256 - width)}" fill="url(#bg)"/>')


def icon(variant="full"):
    return f'''<svg width="512" height="512" viewBox="0 0 512 512" xmlns="http://www.w3.org/2000/svg">
  <defs>
    {DEFS}
  </defs>
  {body(BORDER[variant])}
  {mark(variant)}
</svg>
'''


def mac_icon():
    # macOS app icon grid: 1024 canvas, 824 body offset 100, soft drop shadow.
    s = 824 / 512
    shadow = ' filter="url(#shadow)"'
    return f'''<svg width="1024" height="1024" viewBox="0 0 1024 1024" xmlns="http://www.w3.org/2000/svg">
  <defs>
    {DEFS}
    <filter id="shadow" x="-20%" y="-20%" width="140%" height="140%">
      <feGaussianBlur in="SourceAlpha" stdDeviation="6"/>
      <feOffset dy="5"/>
      <feComponentTransfer><feFuncA type="linear" slope="0.35"/></feComponentTransfer>
      <feMerge><feMergeNode/><feMergeNode in="SourceGraphic"/></feMerge>
    </filter>
  </defs>
  <g transform="translate(100 100) scale({s:g})">
    {body(BORDER["full"], shadow)}
    {mark("full")}
  </g>
</svg>
'''


def render(svg_text, size, out_png, workdir):
    """Exact-size, transparent render of an SVG through headless Chromium."""
    svg = os.path.join(workdir, f"src_{abs(hash(svg_text))}.svg")
    with open(svg, "w") as f:
        f.write(svg_text)
    html = os.path.join(workdir, f"page_{size}.html")
    with open(html, "w") as f:
        f.write(f'<html><body style="margin:0;background:transparent">'
                f'<img src="file://{svg}" width="{size}" height="{size}" style="display:block"></body></html>')
    browser = shutil.which("chromium") or shutil.which("google-chrome") or shutil.which("chrome")
    if not browser:
        sys.exit("chromium or google-chrome is required to render PNGs")
    subprocess.run([browser, "--headless=new", "--disable-gpu", "--no-sandbox", "--hide-scrollbars",
                    "--force-device-scale-factor=1", "--default-background-color=00000000",
                    f"--window-size={size},{size}", f"--screenshot={out_png}", f"file://{html}"],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def write_icns(path, entries):
    """entries: list of (OSType, png bytes). Modern macOS accepts PNG payloads for all of these."""
    chunks = b"".join(t.encode() + struct.pack(">I", 8 + len(d)) + d for t, d in entries)
    with open(path, "wb") as f:
        f.write(b"icns" + struct.pack(">I", 8 + len(chunks)) + chunks)


def store_last_frame_as_png(path, png):
    """Some ImageMagick versions write the 256 px frame of an .ico uncompressed
    (three times the file size): replace it, the last one, with its PNG."""
    with open(path, "rb") as f:
        data = bytearray(f.read())
    entry = 6 + 16 * (struct.unpack_from("<H", data, 4)[0] - 1)
    offset = struct.unpack_from("<I", data, entry + 12)[0]
    struct.pack_into("<I", data, entry + 8, len(png))
    data[offset:] = png
    with open(path, "wb") as f:
        f.write(data)


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    icons = os.path.join(root, "icons")
    full, px16, px32, mac = icon("full"), icon("px16"), icon("px32"), mac_icon()

    with open(os.path.join(icons, "phonometrica.svg"), "w") as f:
        f.write(full)

    with tempfile.TemporaryDirectory() as tmp:
        def png(svg_text, size, tag):
            out = os.path.join(tmp, f"{tag}_{size}.png")
            render(svg_text, size, out, tmp)
            return out

        # Windows: hand-aligned variants where pixels are scarce.
        ico_pngs = [png(px16, 16, "w"), png(px16, 24, "w"), png(px32, 32, "w")]
        for src, n in zip(ico_pngs, (16, 24, 32)):
            shutil.copyfile(src, os.path.join(icons, f"phonometrica-{n}.png"))
        ico_pngs += [png(full, n, "w") for n in (48, 64, 128, 256)]
        ico = os.path.join(icons, "phonometrica.ico")
        subprocess.run(["magick", *ico_pngs, ico], check=True)
        with open(ico_pngs[-1], "rb") as f:
            store_last_frame_as_png(ico, f.read())

        # macOS
        mac_png = {n: png(mac, n, "m") for n in (16, 32, 64, 128, 256, 512, 1024)}
        read = lambda n: open(mac_png[n], "rb").read()
        write_icns(os.path.join(icons, "phonometrica.icns"), [
            ("icp4", read(16)), ("icp5", read(32)), ("icp6", read(64)),
            ("ic07", read(128)), ("ic08", read(256)), ("ic09", read(512)), ("ic10", read(1024)),
            ("ic11", read(32)), ("ic12", read(64)), ("ic13", read(256)), ("ic14", read(512)),
        ])
    print("wrote icons/phonometrica.{svg,ico,icns} and icons/phonometrica-{16,24,32}.png")


if __name__ == "__main__":
    main()
