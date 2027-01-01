#!/usr/bin/env python3
"""Render a flat PNG preview (1280x628 tab area) of every tab of a modular EQ skin source.

usage: preview-eq-skin.py --mpckit MPCKIT_DIR [--skin skin] --out DIR [--banks]

An approximation for layout review, not the host renderer: Image/Button/Knob pictures are composited, labels are drawn with the skin font,
Value labels show a sample text, film strips show frame 0 (the band colour bars show frame 1, rings the middle frame), the GPU overlay
rectangles are hatched. Radio groups highlight the selected preview step.
Conditional components are drawn only at their indexed step or within their inclusive step range. Every handle is at
step 0 unless `views` names it (Renderer(skin, mpckit, views={"Parameter 729": 1})), so the two views of a page are never drawn on top of each other.
Every view of VIEWS gets its own picture, and the first page of every list stands in lists.png. --banks draws the Q-Link areas with the ids of their knobs, and numbers the cursor stops in the order of the host's
right key (row by row, tops within ROW_TOLERANCE px are one row).
"""
import argparse
import importlib.util
import json
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont


VIEWS = {   # {tab: {suffix: {host id: step}}}
    "EQ": {"": {}, "-tilt": {"selected_filterType": 9}, "-cut": {"selected_filterType": 3, "chip_page": 1}, "-notes": {"view_toolbar": 1}, "-full": {"view_fullscreen": 1}},
    "DYNAMIC": {"": {}, "-spectral": {"view_dynamic": 1}},
    "ANALYZER": {f"-{name}": {"analyzer_mode": step} for step, name in enumerate(("spectrum", "rta", "spectrogram", "waterfall", "gonio", "stereo", "wave"))},
    "STEREO": {"": {}, "-band": {"view_stereo": 1}, "-tilt": {"view_stereo": 1, "selected_filterType": 9}},
    "OUTPUT": {"": {}, "-advanced": {"view_output": 1}},
}
ROW_TOLERANCE = 30   # measured on MPC XL: tops 30 px apart are one row, 56 px apart are two


def load(path):
    return json.loads(Path(path).read_text())


def cursor_rows(stops):
    """[(x, y, item)] in the order of the host's right key: rows from the top, each from the left."""
    rows = []
    for stop in sorted(stops, key=lambda s: (s[1], s[0])):
        if rows and stop[1] - rows[-1][0][1] <= ROW_TOLERANCE:
            rows[-1].append(stop)
        else:
            rows.append([stop])
    return [sorted(row, key=lambda s: s[0]) for row in rows]


class Renderer:
    def __init__(self, skin, mpckit, views=None):
        self.views = views or {}
        sys.path.insert(0, str(mpckit))
        from components.style import shared_font_path
        self.font_file = str(shared_font_path())
        self.skin = skin
        self.res = skin / "resources"
        self.defs = {d["key"]: d["value"] for d in load(skin / "tui-common.json")["pageData"]["componentDefinitions"]["localComponentDefinitions"]}

    def font(self, height):
        return ImageFont.truetype(self.font_file, max(8, round(float(height) / 1.51)))

    def picture(self, name):
        path = self.res / name
        return Image.open(path).convert("RGBA") if name and path.is_file() else None

    @staticmethod
    def colour(text):
        text = text.lstrip("#")
        if len(text) == 8:
            return (int(text[2:4], 16), int(text[4:6], 16), int(text[6:8], 16), int(text[0:2], 16))
        return (0, 0, 0, 0)

    def enabled(self, bounds):
        """Check indexed and ranged gates (default step 0; self.views[<handle>] overrides)."""
        for handle in bounds.get("additionalInvalidatingHandles", []):
            parts = handle.split("/")
            step = self.views.get(parts[-1], 0)
            if parts[0] == "IndexedEnabling" and int(parts[1]) != step:
                return False
            if parts[0] == "RangedEnabling" and not int(parts[1]) <= step <= int(parts[2]):
                return False
        return True

    def render_children(self, canvas, definition, ox, oy, w, h, scope=None):
        """scope: what the handle names of this definition stand for on the page."""
        scope = scope or {}
        draw = ImageDraw.Draw(canvas, "RGBA")
        for child in definition["componentsData"]:
            data = child["componentData"]
            bounds = child["bounds"]
            if not self.enabled(bounds):
                continue
            x, y, bw, bh = (float(v) for v in bounds["bounds"].split())
            if bounds["boundsType"] == "Proportional":
                x, y, bw, bh = x * w, y * h, bw * w, bh * h
            x, y = ox + x, oy + y
            kind, info = data["type"], data["data"]
            if kind == "Label":
                style = info["textStyle"]
                text = info.get("text") or ("--" if info["type"] != "Text" else "")
                if info["type"] == "Value":
                    text = "100 Hz"
                colour = self.colour(style["colour"])
                font = self.font(style["font"]["height"])
                j = style["justification"]
                ax = x + bw / 2 if "horizontallyCentred" in j else x + bw if j.startswith("right") else x
                anchor = ("m" if "horizontallyCentred" in j else "r" if j.startswith("right") else "l") + "m"
                draw.text((ax, y + bh / 2), text, font=font, fill=colour, anchor=anchor)
            elif kind == "Image":
                image = self.picture(info.get("image"))
                if image is None:
                    continue
                frames = info.get("numFrames")
                if frames:
                    fh = image.height // frames
                    index = 1 if "band_bar" in info["image"] else frames // 2 if "ring" in info["image"] else 0
                    image = image.crop((0, index * fh, image.width, (index + 1) * fh))
                canvas.alpha_composite(image.resize((int(bw), int(bh))), (int(x), int(y)))
            elif kind == "Button":
                handle = info.get("handleName", "")
                step = self.views.get(scope.get(handle, handle).split("/")[-1], 0)
                lit = info["buttonId"] == step if info["numButtonsInGroup"] > 1 else bool(step)
                image = self.picture(info["onImage"] if lit else info["offImage"])
                if image is not None:
                    canvas.alpha_composite(image, (int(x + (bw - image.width) / 2), int(y + (bh - image.height) / 2)))
            elif kind == "Knob":
                image = self.picture(info.get("foregroundImage"))
                if image is not None:
                    size = int(min(bw, bh))
                    canvas.alpha_composite(image.resize((size, size)).rotate(-40), (int(x), int(y)))
            elif kind in self.defs:
                sub = self.defs[kind]
                bg = sub["backgroundData"]["unfocussed"]
                fill = self.colour(bg["colour"]) if bg["colour"] not in ("0", "") else (0, 0, 0, 0)
                if fill[3]:
                    draw.rectangle((x, y, x + bw - 1, y + bh - 1), fill=fill)
                self.render_children(canvas, sub, x, y, bw, bh, {m["key"]: scope.get(m["value"], m["value"]) for m in child["handle remapping"]["map"]})

    def tab(self, folder, overlay):
        screen = load(folder / "screen01.json")["tui"]
        definition = screen["componentDefinition"]
        canvas = Image.new("RGBA", (1280, 628), self.colour(definition["backgroundData"]["unfocussed"]["colour"]))
        self.render_children(canvas, definition, 0, 0, 1280, 628)
        return screen["tabName"], canvas


    def stops(self, folder):
        """[(x, y, entry)] of the shown stops of the hardware cursor."""
        parts = load(folder / "screen01.json")["tui"]["componentDefinition"]["componentsData"]
        return [(*map(float, c["bounds"]["bounds"].split()[:2]), c) for c in parts if c["bounds"]["acceptsHWFocus"] == "Yes" and self.enabled(c["bounds"])]


def draw_banks(canvas, renderer, generator, host, folder, tab, view):
    draw = ImageDraw.Draw(canvas, "RGBA")
    names = {index: name for name, index in host.index.items()}
    def target(knob):
        for ident, gate, first, last in generator.qlink_targets(host, tab).get(knob, []):
            if gate is None or first <= view.get(gate, 0) <= last:
                return ident
        return None
    for bank, area in enumerate(load(folder / "screen01.json")["tui"]["qlinkBoundsData"]):
        x, y, w, h = map(int, area.split())
        draw.rectangle((x, y, x + w - 1, y + h - 1), outline=(255, 210, 0, 255), width=2)
        draw.rectangle((x, y, x + 25, y + 25), fill=(255, 210, 0, 130))   # about the size of the host's Q mark
        for k in range(4):
            draw.text((x + 30 + k * (w - 30) / 4, y - 9 if y > 100 else y + h + 9), f"{4 * bank + k + 1} {target(4 * bank + k + 1) or '-'}", font=renderer.font(16), fill=(255, 210, 0, 255), anchor="lm")
    number = 0
    for row in cursor_rows(renderer.stops(folder)):
        for x, y, _ in row:
            number += 1
            draw.ellipse((x - 2, y - 2, x + 20, y + 20), fill=(220, 40, 90, 230))
            draw.text((x + 9, y + 9), str(number), font=renderer.font(18), fill=(255, 255, 255, 255), anchor="mm")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--mpckit", required=True, type=Path)
    parser.add_argument("--skin", type=Path, default=Path(__file__).resolve().parents[1] / "skin")
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--banks", action="store_true")
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    spec = importlib.util.spec_from_file_location("generator", Path(__file__).with_name("generate-eq-skin.py"))
    generator = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(generator)
    regions = {tab: page["region"] for tab, page in generator.overlay_pages().items()}
    host = generator.Host()
    band = host.p("b1_filterType")   # the shown slot is the first band
    for folder, tab, suffix, view in [(folder, tab, suffix, view) for folder, tab in zip(sorted(args.skin.glob("tab??")), generator.TABS) for suffix, view in VIEWS[tab].items()]:
        steps = {host.p(ident): step for ident, step in view.items()}
        steps[band] = view.get("selected_filterType", 0)
        renderer = Renderer(args.skin, args.mpckit, steps)
        name, canvas = renderer.tab(folder, None)
        if args.banks:
            draw_banks(canvas, renderer, generator, host, folder, tab, view)
        x, y, w, h = regions["EQ FULL" if view.get("view_fullscreen") else name]
        rect = (x, y - 110, x + w, y - 110 + h)
        draw = ImageDraw.Draw(canvas, "RGBA")
        draw.rectangle(rect, outline=(76, 200, 239, 200))
        for k in range(rect[0] - rect[1], rect[2], 24):
            draw.line((max(rect[0], k + rect[1]), max(rect[1], rect[1] + (rect[0] - k)) if False else rect[1], min(rect[2], k + rect[3]), rect[3]), fill=(76, 200, 239, 30))
        draw.text((rect[0] + 12, rect[1] + 8), "GPU overlay (drawn live by the plugin)", fill=(76, 200, 239, 200), font=renderer.font(20))
        full = Image.new("RGBA", (1280, 800), (0, 0, 0, 255))
        full.alpha_composite(canvas, (0, 110))
        ImageDraw.Draw(full).text((20, 40), "host header (not part of the skin)", fill=(120, 120, 120, 255), font=renderer.font(20))
        ImageDraw.Draw(full).text((20, 755), "EQ      DYNAMIC      ANALYZER      STEREO      OUTPUT   (host tabs)", fill=(200, 200, 200, 255), font=renderer.font(24))
        full.convert("RGB").save(args.out / f"{folder.name}-{name.lower()}{suffix}.png")
    renderer = Renderer(args.skin, args.mpckit)
    lists = sorted((name for name in renderer.defs if name.startswith("eq list ")), key=lambda name: int(name.split()[-1]))
    sheet = Image.new("RGBA", (440 * 6, 800 * -(-len(lists) // 6)), (0, 0, 0, 255))
    for i, name in enumerate(lists):
        renderer.render_children(sheet, renderer.defs[name], 440 * (i % 6), 800 * (i // 6), 1280, 800)
    sheet.convert("RGB").save(args.out / "lists.png")
    print(f"wrote previews to {args.out}")


if __name__ == "__main__":
    main()
