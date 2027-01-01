#!/usr/bin/env python3
"""Generate skin/browser_images/trackedit.png (64x64 RGBA) for MPC OS 3.11+ Main Mode TRACK EDIT button."""
import math
import re
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

ROOT = Path(__file__).resolve().parent.parent
STUDIO_COLORS_H = ROOT / "platform/MPC/SDKAdapter/include/SDKAdapter/StudioColors.h"
BAND_PALETTE_DEF = ROOT / "platform/MPC/SDKAdapter/include/SDKAdapter/BandPalette.def"
OUT_PATH = ROOT / "skin/browser_images/trackedit.png"


def hex_rgb(hex_str: str):
    value = int(hex_str, 16)
    return ((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF)


def load_studio_tokens():
    text = STUDIO_COLORS_H.read_text(encoding="utf-8")
    tokens = {}
    for name, value in re.findall(r"inline constexpr uint32_t (\w+) = 0x([0-9a-fA-F]{6})ffu;", text):
        tokens[name] = hex_rgb(value)
    return tokens


def load_band_colors():
    text = BAND_PALETTE_DEF.read_text(encoding="utf-8")
    return [hex_rgb(value) for value in re.findall(r"BAND_COLOUR\(\d+,\s*0x([0-9a-fA-F]{6}),", text)]


def lerp_rgb(a, b, t):
    return tuple(int(round(a[i] + (b[i] - a[i]) * t)) for i in range(3))


def lerp_stops(stops, t):
    t = max(0.0, min(1.0, t))
    scaled = t * (len(stops) - 1)
    idx = min(int(scaled), len(stops) - 2)
    return lerp_rgb(stops[idx], stops[idx + 1], scaled - idx)


def render_icon(size: int = 64, scale: int = 4) -> Image.Image:
    tokens = load_studio_tokens()
    bands = load_band_colors()
    bg_rgb = tokens["canvas"]
    panel_rgb = tokens["panel"]
    text_rgb = tokens["text"]
    purple = bands[0]
    yellow = bands[1]
    teal = bands[2]
    pink = bands[4]

    s = size * scale
    cx = cy = (s - 1) / 2.0
    outer_r = s * 0.468
    inner_r = s * 0.438

    yy, xx = np.mgrid[0:s, 0:s].astype(np.float32)
    dist = np.sqrt((xx - cx) ** 2 + (yy - cy) ** 2)

    outer_alpha = np.clip(outer_r + 0.75 - dist, 0.0, 1.0)
    inner_alpha = np.clip(inner_r + 0.75 - dist, 0.0, 1.0)

    # Radial medallion backdrop from Studio panel -> canvas.
    norm_r = np.clip(dist / inner_r, 0.0, 1.0)
    inner = np.zeros((s, s, 3), dtype=np.float32)
    for c in range(3):
        inner[..., c] = panel_rgb[c] * (1.0 - norm_r * 0.65) + bg_rgb[c] * (norm_r * 0.65)

    # Gradient rim matching the EQ band palette.
    t_x = np.clip((xx - (cx - outer_r)) / (2.0 * outer_r), 0.0, 1.0)
    rim_rgb = np.zeros((s, s, 3), dtype=np.float32)
    for x in range(s):
        col = lerp_stops([purple, teal, yellow, pink], float(t_x[0, x]))
        rim_rgb[:, x, :] = col

    rim_strength = 0.72
    bg_arr = np.array(bg_rgb, dtype=np.float32)
    rim_mix = bg_arr * (1.0 - rim_strength) + rim_rgb * rim_strength
    edge_blend = np.clip((dist - (inner_r - 0.5)) / 1.5, 0.0, 1.0)[..., None]

    canvas = np.zeros((s, s, 4), dtype=np.float32)
    canvas[..., :3] = np.clip(inner * (1.0 - edge_blend) + rim_mix * edge_blend, 0.0, 255.0)
    canvas[..., 3] = outer_alpha * 255.0
    base = Image.fromarray(canvas.astype(np.uint8), "RGBA")

    # Subtle EQ center line + bell response curves clipped inside the medallion.
    eq_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    glow_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ed = ImageDraw.Draw(eq_layer)
    gd = ImageDraw.Draw(glow_layer)

    grid_rgb = tokens["grid"]
    ed.line(((cx - inner_r, cy), (cx + inner_r, cy)), fill=(*grid_rgb, 150), width=max(1, int(round(0.9 * scale))))

    def bell_curve(u, center, amp, width):
        d = (u - center) / width
        return -amp * math.exp(-d * d)

    def draw_response(color, width_px, glow_alpha, fn):
        pts = []
        for i in range(s):
            u = i / float(s - 1)
            x = cx - inner_r + u * (2.0 * inner_r)
            y = cy + fn(u) * inner_r
            pts.append((x, y))
        gd.line(pts, fill=(*color, glow_alpha), width=width_px * 3, joint="curve")
        ed.line(pts, fill=(*color, 240), width=width_px, joint="curve")

    draw_response(teal, int(round(1.6 * scale)), 95, lambda u: bell_curve(u, 0.30, 0.42, 0.16))
    draw_response(purple, int(round(1.6 * scale)), 95, lambda u: -bell_curve(u, 0.47, 0.36, 0.14))
    draw_response(yellow, int(round(2.0 * scale)), 125, lambda u: bell_curve(u, 0.30, 0.42, 0.16) - bell_curve(u, 0.47, 0.36, 0.14) + bell_curve(u, 0.62, 0.22, 0.18))

    # Band node markers.
    for u, dy, color in ((0.30, -0.42, teal), (0.47, 0.36, purple)):
        nx = cx - inner_r + u * (2.0 * inner_r)
        ny = cy + dy * inner_r
        r = 2.4 * scale
        ed.ellipse((nx - r, ny - r, nx + r, ny + r), fill=(*color, 255), outline=(*text_rgb, 230), width=max(1, int(round(0.7 * scale))))

    glow_layer = glow_layer.filter(ImageFilter.GaussianBlur(radius=2.4 * scale))
    waves = Image.alpha_composite(glow_layer, eq_layer)

    clip_mask = Image.fromarray((inner_alpha * 255.0).astype(np.uint8), "L")
    base = Image.composite(Image.alpha_composite(base, waves), base, clip_mask)

    # White right-pointing arrow cue (SDK browser-images.md convention).
    arrow_layer = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    ad = ImageDraw.Draw(arrow_layer)
    ax0, ax1 = s * 0.56, s * 0.77
    ay_mid, ay_half = s * 0.50, s * 0.145
    halo_pad = 2.0 * scale
    ad.polygon([
        (ax0 - halo_pad * 0.65, ay_mid - ay_half - halo_pad * 0.75),
        (ax1 + halo_pad * 0.95, ay_mid),
        (ax0 - halo_pad * 0.65, ay_mid + ay_half + halo_pad * 0.75),
    ], fill=(*bg_rgb, 195))
    ad.polygon([
        (ax0, ay_mid - ay_half),
        (ax1, ay_mid),
        (ax0, ay_mid + ay_half),
    ], fill=(*text_rgb, 245))
    base = Image.composite(Image.alpha_composite(base, arrow_layer), base, clip_mask)

    # Crisp subtle rim pass.
    rim_top = Image.new("RGBA", (s, s), (0, 0, 0, 0))
    rd = ImageDraw.Draw(rim_top)
    pad = (s - outer_r * 2.0) / 2.0
    rd.ellipse((pad, pad, s - 1 - pad, s - 1 - pad), outline=(*teal, 75), width=max(1, int(round(0.9 * scale))))
    out = Image.alpha_composite(base, rim_top)
    return out.resize((size, size), Image.Resampling.LANCZOS)


def main():
    OUT_PATH.parent.mkdir(parents=True, exist_ok=True)
    img = render_icon(64, 4)
    img.save(OUT_PATH, "PNG")
    print(f"wrote {OUT_PATH} ({img.size[0]}x{img.size[1]} {img.mode})")


if __name__ == "__main__":
    main()
