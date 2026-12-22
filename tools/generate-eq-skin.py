#!/usr/bin/env python3
"""Generate the SynthyBoyEQ MPC skin (skin/tab01..tab05, resources, Q-Links) from the pinned MpcKit native components.

usage: generate-eq-skin.py --mpckit MPCKIT_DIR [--out skin] [--check]

Every `Parameter N` handle is the HOST INDEX of a parameter id, read from platform/MPC/SDKAdapter/params.lock (line number = index,
the file the host-side C++ test keeps equal to HostParams.h). Choice strings are read from HostParams.h, band-field Q-Links from
BandFields.def / PageHostFields.def, overlay markers and instance rectangles from MpcKitAnalyzer.h. Nothing is copied by hand.
The graph / spectrum rectangles of the GPU overlay are left empty; the marker and instance pictures (overlay hooks) are never rewritten.
An alternate --out copies the overlay hooks and places ChoiceListTargets.h alongside the preview.
--check writes nothing, prints the differing files and exits 1 on a difference.
"""
import argparse
import copy
import difflib
import json
import math
import re
import shutil
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
ADAPTER = ROOT / "platform/MPC/SDKAdapter"
LOCK = ADAPTER / "params.lock"
HOST_PARAMS_H = ADAPTER / "include/SDKAdapter/HostParams.h"
TARGETS_H = ADAPTER / "include/SDKAdapter/ChoiceListTargets.h"
PAGE_DEF = ADAPTER / "include/SDKAdapter/PageHostFields.def"
BAND_DEF = ROOT / "plugin/ParameterRegistry/include/ParameterRegistry/BandFields.def"
BAND_BINDING_H = ADAPTER / "include/SDKAdapter/BandBinding.h"
ADVANCED_DEF = ADAPTER / "include/SDKAdapter/AdvancedHostFields.def"
ANALYZER_H = ADAPTER / "include/SDKAdapter/MpcKitAnalyzer.h"
PALETTE_DEF = ADAPTER / "include/SDKAdapter/BandPalette.def"
STUDIO_COLORS_H = ADAPTER / "include/SDKAdapter/StudioColors.h"
STUDIO_COLORS = {
    "canvas": "surface.canvas",
    "plot": "theme.neon.bg1",
    "well": "surface.control",
    "panel": "surface.panel",
    "selection": "menu.selection",
    "border": "panel.border",
    "grid": "theme.neon.grid",
    "axis": "focus.cyan",
    "text": "text.value",
    "caption": "text.caption",
    "muted": "text.muted",
    "onBright": "radio.active.text",
    "mint": "accent.cyan",
    "olive": "accent.green",
    "amber": "meter.warning",
    "orange": "fx_tile.cpu.accent",
    "red": "accent.red",
    "lavender": "theme.neon.src.4",
    "pink": "theme.neon.src.5",
    "greenDark": "radio.active.bottom",
}
INFO = {"version": 1, "type": "CompleteDescription"}
TABS = ("EQ", "DYNAMIC", "ANALYZER", "STEREO", "OUTPUT")
# Pictures that the overlay detector reads; the generator never rewrites them (see test-generate-eq-skin.py).
HOOK_PICTURES = re.compile(r"eq_(eq|dynamic|stereo|output)_marker_[01]\.png|eq_analyzer_(left|right)\.png|eq_overlay_instance\.png")
FILTER_NAMES = {"Bell": "Bell", "LowShelf": "Low Shelf", "HighShelf": "High Shelf", "LowCut": "Low Cut", "HighCut": "High Cut",
                "Notch": "Notch", "BandPass": "Band Pass", "AllPass": "All Pass", "TiltShelf": "Tilt Shelf", "FlatTilt": "Flat Tilt"}
PLACEMENT_NAMES = {"Stereo": "Stereo", "Left": "Left", "Right": "Right", "Mid": "Mid", "Side": "Side"}


# ---------------------------------------------------------------- host tables (read from the C++ sources)
def host_ids():
    ids = [line.strip() for line in LOCK.read_text().splitlines() if line.strip()]
    if len(set(ids)) != len(ids):
        raise ValueError("params.lock holds a duplicate id")
    return {name: index for index, name in enumerate(ids)}


def host_choices():
    """{id: [choice strings]} from the `choice("id","Label",{...})` calls of HostParams.h."""
    out = {}
    for match in re.finditer(r'choice\("(\w+)","[^"]*",\{([^}]*)\}', HOST_PARAMS_H.read_text()):
        out[match.group(1)] = re.findall(r'"([^"]*)"', match.group(2))
    # RTA resolution is a bounded integer, not a string enum. Give every
    # supported step a row without reducing the range of continuous controls.
    resolution = re.search(r'integer\("analyzer_rta_resolution","[^"]+",(\d+),(\d+),', HOST_PARAMS_H.read_text())
    if not resolution:
        raise ValueError("HostParams.h: missing RTA resolution bounds")
    low, high = map(int, resolution.groups())
    out["analyzer_rta_resolution"] = [str(n) for n in range(low, high + 1)]
    # advanced block: ADV_PARAM(Choice,Enum,"id",...,"a|b|c",role) and ADV_SLOT(Choice,Enum,"proxy",...,"a|b|c"); the choices are the last quoted string
    for line in ADVANCED_DEF.read_text().splitlines():
        if re.match(r"ADV_(PARAM|SLOT)\(Choice,", line):
            strings = re.findall(r'"([^"]*)"', line)
            out[strings[0]] = strings[-1].split("|")
    return out


def band_fields():
    rows = []
    for line in BAND_DEF.read_text().splitlines():
        match = re.fullmatch(r'BAND_FIELD\((\w+),\s*(\d+),\s*(\w+),\s*"([^"]+)",\s*(\d+)\)', line.strip())
        if match:
            rows.append({"key": match.group(3), "label": match.group(4), "qlink": int(match.group(5))})
    return rows


def page_fields():
    rows = []
    for line in PAGE_DEF.read_text().splitlines():
        match = re.fullmatch(r'PAGE_HOST_FIELD\((\w+),\s*"(\w+)",\s*"(\w+)",\s*"([^"]+)",\s*(\d+)\)', line.strip())
        if match:
            rows.append({"tab": match.group(1), "key": match.group(3), "label": match.group(4), "qlink": int(match.group(5))})
    return rows


def binding_names(array):
    text = BAND_BINDING_H.read_text()
    block = re.search(array + r"\{(.*?)\};", text, re.S).group(1)
    return [item.strip().split("::")[-1] for item in block.split(",") if item.strip()]


def overlay_pages():
    """{tab name: {rect, markers[(rect, rgb)], instance rect}} from AnalyzerPages in MpcKitAnalyzer.h."""
    pages = {}
    pattern = re.compile(r'\{"([\w-]+)","([\w ]+)",(\d+),\d+,\{(\d+),(\d+),(\d+),(\d+)\},\w+,\{\{\{(\d+),(\d+),(\d+),(\d+)\},0x([0-9a-f]+),studio::canvasRgb\},'
                         r'\{\{(\d+),(\d+),(\d+),(\d+)\},0x([0-9a-f]+),studio::canvasRgb\}\},\{(\d+),(\d+),(\d+),(\d+)\}\}')
    for match in pattern.finditer(ANALYZER_H.read_text()):
        g = match.groups()
        pages[g[1]] = {"name": g[0], "region": list(map(int, g[3:7])), "left": (list(map(int, g[7:11])), int(g[11], 16)),
                       "right": (list(map(int, g[12:16])), int(g[16], 16)), "instance": list(map(int, g[17:21]))}
    if set(pages) != set(TABS) | {"EQ FULL"}:
        raise ValueError(f"AnalyzerPages parse failed: {sorted(pages)}")
    return pages


def band_palette():
    """[(first slot, 0xRRGGBB, name)] from BandPalette.def: the one band colour table the C++ overlay reads as well (BandPalette.h)."""
    rows = []
    for line in PALETTE_DEF.read_text().splitlines():
        match = re.fullmatch(r'BAND_COLOUR\((\d+),\s*0x([0-9a-fA-F]{6}),\s*"(\w+)"\)', line.strip())
        if match:
            rows.append((int(match.group(1)), int(match.group(2), 16), match.group(3)))
    if not rows or rows[0][0] != 0:
        raise ValueError("BandPalette.def: the first colour must start at slot 0")
    return rows


def band_colour(slot):
    """The palette row of a slot: the last row whose first slot is <= slot (the rule of bandColour() in BandPalette.h)."""
    at = None
    for row in band_palette():
        if row[0] <= slot:
            at = row
    return at


class Host:
    def __init__(self):
        self.index = host_ids()
        self.choices = host_choices()
        self.bands = band_fields()
        self.pages = page_fields()

    def p(self, ident):
        """The skin handle `Parameter N` of a host id."""
        if ident not in self.index:
            raise KeyError(f"host id not in params.lock: {ident}")
        return f"Parameter {self.index[ident]}"

    def selected(self, key):
        return self.p(f"selected_{key}")

    def page(self, tab, key):
        return self.p(f"{tab}_{key}")


# ---------------------------------------------------------------- toolbar icons (MpcKit has only power, close, trash, move_left/right and the wave icons)
def _arrow_head(pen, tip, direction, size, colour, width):
    """Two strokes of an arrow head at `tip` pointing along `direction` (unit vector)."""
    dx, dy = direction
    for sign in (1, -1):
        angle = math.radians(35) * sign
        bx = -(dx * math.cos(angle) - dy * math.sin(angle))
        by = -(dx * math.sin(angle) + dy * math.cos(angle))
        pen.line((tip, (tip[0] + bx * size, tip[1] + by * size)), fill=colour, width=width, joint="curve")


def _icon_undo(pen, x, y, s, colour, width, redo=False):
    cx, cy, r = x + s * .5, y + s * .62, s * .3
    points = [(cx + r * math.cos(math.radians(a)), cy - r * math.sin(math.radians(a))) for a in range(-20, 181, 8)]
    if redo:
        points = [(2 * cx - px, py) for px, py in points]
    pen.line(points, fill=colour, width=width, joint="curve")
    end, before = points[-1], points[-3]
    norm = math.hypot(end[0] - before[0], end[1] - before[1])
    _arrow_head(pen, (end[0], end[1] + s * .03), ((end[0] - before[0]) / norm, (end[1] - before[1]) / norm), s * .24, colour, width)


def _icon_redo(pen, x, y, s, colour, width):
    _icon_undo(pen, x, y, s, colour, width, redo=True)


def _icon_swap(pen, x, y, s, colour, width):
    for row, sign in ((.34, 1), (.66, -1)):
        a, b = (x + s * .16, x + s * .84)[::sign]
        pen.line(((a, y + s * row), (b, y + s * row)), fill=colour, width=width)
        _arrow_head(pen, (b, y + s * row), (sign, 0), s * .2, colour, width)


def _icon_spectrum(pen, x, y, s, colour, width):
    for i, h in enumerate((.35, .6, .45, .8, .55, .3)):
        left = x + s * (.12 + i * .13)
        pen.rectangle((left, y + s * (.86 - h * .8), left + s * .08, y + s * .86), fill=colour)


def _icon_keys(pen, x, y, s, colour, width):
    pen.rounded_rectangle((x + s * .1, y + s * .2, x + s * .9, y + s * .8), radius=s * .06, outline=colour, width=width)
    for k in (.3, .5, .7):
        pen.line(((x + s * k, y + s * .5), (x + s * k, y + s * .8)), fill=colour, width=max(1, width // 2))
    for k in (.3, .5, .7):
        pen.rectangle((x + s * (k - .05), y + s * .2, x + s * (k + .05), y + s * .55), fill=colour)


def _icon_sketch(pen, x, y, s, colour, width):
    points = [(x + s * (.12 + .76 * t / 20), y + s * (.5 - .3 * math.sin(math.pi * 1.5 * t / 20) * (1 if t < 14 else .6))) for t in range(21)]
    pen.line(points, fill=colour, width=width, joint="curve")


def _icon_zoom(pen, x, y, s, colour, width, sign=0):
    cx, cy, r = x + s * .44, y + s * .44, s * .28
    pen.ellipse((cx - r, cy - r, cx + r, cy + r), outline=colour, width=width)
    pen.line(((cx + r * .72, cy + r * .72), (x + s * .86, y + s * .86)), fill=colour, width=width + 1)
    pen.line(((cx - r * .5, cy), (cx + r * .5, cy)), fill=colour, width=width)
    if sign > 0:
        pen.line(((cx, cy - r * .5), (cx, cy + r * .5)), fill=colour, width=width)


def _icon_zoom_in(pen, x, y, s, colour, width):
    _icon_zoom(pen, x, y, s, colour, width, 1)


def _icon_zoom_out(pen, x, y, s, colour, width):
    _icon_zoom(pen, x, y, s, colour, width, 0)


def _icon_fullscreen(pen, x, y, s, colour, width):
    for sx, sy in ((1, 1), (-1, 1), (1, -1), (-1, -1)):
        corner = (x + s * (.5 + sx * .32), y + s * (.5 + sy * .32))
        pen.line(((corner[0] - sx * s * .2, corner[1]), corner, (corner[0], corner[1] - sy * s * .2)), fill=colour, width=width, joint="curve")


def _icon_dots(pen, x, y, s, colour, width):
    for k in (.25, .5, .75):
        r = s * .06
        pen.ellipse((x + s * .5 - r, y + s * k - r, x + s * .5 + r, y + s * k + r), fill=colour)


def _icon_plus(pen, x, y, s, colour, width):
    pen.line(((x + s * .2, y + s * .5), (x + s * .8, y + s * .5)), fill=colour, width=width)
    pen.line(((x + s * .5, y + s * .2), (x + s * .5, y + s * .8)), fill=colour, width=width)


def _icon_layers(pen, x, y, s, colour, width):
    for k in (0, .16):
        top = y + s * (.18 + k)
        pen.line(((x + s * .12, top + s * .2), (x + s * .5, top), (x + s * .88, top + s * .2), (x + s * .5, top + s * .4), (x + s * .12, top + s * .2)), fill=colour, width=width, joint="curve")


BUTTON_FONT = []   # the MpcKit button font factory (set by Kit), used by the letter icons


def _icon_solo(pen, x, y, s, colour, width):
    """The letter S in the MpcKit face."""
    pen.text((x + s * .5, y + s * .52), "S", font=BUTTON_FONT[0](round(s * .95)), fill=colour, anchor="mm")


def _icon_duplicate(pen, x, y, s, colour, width):
    pen.rounded_rectangle((x + s * .12, y + s * .3, x + s * .66, y + s * .88), radius=s * .07, outline=colour, width=width)
    pen.line(((x + s * .34, y + s * .3), (x + s * .34, y + s * .14), (x + s * .88, y + s * .14), (x + s * .88, y + s * .7), (x + s * .66, y + s * .7)), fill=colour, width=width, joint="curve")


def _icon_split(pen, x, y, s, colour, width):
    for k, (top, bottom) in zip((.3, .5, .7), ((.3, .7), (.18, .82), (.3, .7))):
        pen.line(((x + s * k, y + s * top), (x + s * k, y + s * bottom)), fill=colour, width=width + 1)


ICONS = {"undo": _icon_undo, "redo": _icon_redo, "swap": _icon_swap, "spectrum": _icon_spectrum, "keys": _icon_keys, "sketch": _icon_sketch,
         "zoom_in": _icon_zoom_in, "zoom_out": _icon_zoom_out, "fullscreen": _icon_fullscreen, "dots": _icon_dots, "plus": _icon_plus, "layers": _icon_layers,
         "solo": _icon_solo, "duplicate": _icon_duplicate, "split": _icon_split}


def _curve(pen, x, y, s, colour, width, f):
    """A response curve f(t) in [-1, 1] over t in [0, 1] inside the s x s icon box."""
    points = [(x + s * (.08 + .84 * t / 40), y + s * (.5 - .32 * f(t / 40))) for t in range(41)]
    pen.line(points, fill=colour, width=width, joint="curve")


def _bump(t, centre, spread):
    return math.exp(-((t - centre) / spread) ** 2)


def _step(t, centre, soft):
    return math.tanh((t - centre) / soft)


# One picture per filter type (the order of BandBinding::types): the shape of its response, drawn as a film strip bound to selected_filterType.
FILTER_ICONS = {"Bell": lambda t: 1.2 * _bump(t, .5, .2) - .2,
                "LowShelf": lambda t: -.5 * _step(t, .5, .12) + .2,
                "HighShelf": lambda t: .5 * _step(t, .5, .12) - .2,
                "LowCut": lambda t: -1 + 1.2 * (.5 + .5 * _step(t, .4, .12)) - .0,
                "HighCut": lambda t: -1 + 1.2 * (.5 - .5 * _step(t, .6, .12)) - .0,
                "Notch": lambda t: .6 - 1.6 * _bump(t, .5, .08),
                "BandPass": lambda t: 1.3 * _bump(t, .5, .2) - .7,
                "AllPass": lambda t: 0.0,
                "TiltShelf": lambda t: .6 - 1.2 * t,
                "FlatTilt": lambda t: -.5 * _step(t, .5, .25)}


# ---------------------------------------------------------------- component construction
LIST_STEPS = 25   # steps of the view_list flag (HostView.h choiceListSteps): 0 = no list open, 1..24 = the list of that id
ROWS_PER_COLUMN = 12   # rows of a choice list column (the screen is 800 px high)


class Kit:
    def __init__(self, mpckit, stage):
        sys.path.insert(0, str(mpckit))
        from components import style
        style.set_color_variant("studio")
        from components.native.button import button as bt
        from components.native.rotary import rotary
        from components.native.selector import selector
        from components.native.panel import panel
        from components.native.name_value import name_value
        self.style, self.bt, self.rotary, self.selector, self.panel, self.nv = style, bt, rotary, selector, panel, name_value
        self.stage = stage
        self.button_font = bt.bold if hasattr(bt, "bold") else bt.semibold
        BUTTON_FONT[:] = [self.button_font]
        # Every dial uses the same filmstrips. Render once per output directory.
        self.defs = {k: v for k, v in self.rotary.build_skin_definitions(stage).items() if "disabled" not in k}
        self.choices = {}   # {skin handle: [row texts]} of every choice parameter (replacement_strings), set by build()
        self.lists = {}  # (tab index, target handle) -> unique, one-based list ID
        self.tab_index = None
        self.flag = None    # skin handle of the view_list parameter ("Choice List Open"), set by build()

    # tokens
    def argb(self, name):
        return self.style.argb(name)

    def font(self, em):
        return self.style.host_font_height(em)

    def entry(self, name, kind, data, rect, handle_map=(), focus="No", hide=True):
        return {"version": 2, "componentData": {"version": 1, "name": name, "type": kind, "data": data},
                "handle remapping": {"version": 1, "map": [{"key": a, "value": b} for a, b in handle_map]},
                "bounds": {"version": 1, "acceptsHWFocus": focus, "showWhenDataModelInvalid": "Hide" if hide else "Show", "whenVisible": "Always",
                           "boundsType": "Absolute", "bounds": " ".join(str(int(v)) for v in rect)}}

    def label(self, rect, text, em=16, colour="text.caption", just="left verticallyCentred", name=None, remap=True):
        label = self.nv._label_component(name or text, "Text", "Data", rect, self.font(em), self.argb(colour), just)
        label["componentData"]["data"]["text"] = text
        label["bounds"]["showWhenDataModelInvalid"] = "Show"
        if remap:   # a top-level widget is bound through its entry: handle remapping of Data (SDK ui-reference 4.4/4.5); Text ignores the value but the handle must resolve
            label["handle remapping"] = {"version": 1, "map": [{"key": "Data", "value": "Parameter 0"}]}
        return label

    def value(self, rect, handle, em=18, colour="accent.cyan", just="horizontallyCentred verticallyCentred", name="value"):
        label = self.nv._label_component(name, "Value", handle, rect, self.font(em), self.argb(colour), just)
        label["bounds"]["showWhenDataModelInvalid"] = "Hide"
        return label

    def panel_parts(self, rect, title=None):
        self.defs.update(self.panel.build_skin_definitions(None))
        return self.panel.inset_panel_parts(rect, title)

    def dial(self, x, y, d, handle, caption, polarity="UniPolar", colour="accent.cyan", width=None):
        """caption above, native two-layer dial, display value below (all bound to the host parameter)."""
        width = width or d + 28
        cx = x + (d - width) // 2
        return [self.label((cx, y, width, 22), caption.upper(), 14, "text.caption", "horizontallyCentred verticallyCentred"),
                self.rotary.dial_part(caption + " dial", (x, y + 24, d, d), polarity, handle=handle),
                self.value((cx, y + 26 + d, width, 28), handle, 20, colour, name=caption + " value")]

    def fit_width(self, variant, text, width, height):
        """The least width >= `width` at which a text face fits (the component raises when it does not)."""
        while True:
            try:
                self.bt.action_pictures({"variant": variant, "text": text, "size": (width, height)})
                return width
            except ValueError:
                width += 2

    def picture_button(self, rect, handle, text=None, icon=None, variant="header_toggle", index=1, count=1, name=None, momentary=False):
        rect = list(rect)
        if icon:
            rect[2] = rect[3]   # an icon face is square (action_art)
        else:
            rect[2] = self.fit_width(variant, text, rect[2], rect[3])
        pictures = self.bt.action_pictures({"variant": variant, "text": text or icon, "icon": icon, "size": (rect[2], rect[3])})
        self.bt.write_pictures(self.stage, pictures)
        bound = f"ResetOnGestureEnd/{handle}" if momentary else handle
        item = self.bt.button(name or text or icon, rect, pictures["on"][0], pictures["off"][0], index, count)
        item["componentData"]["data"]["handleName"] = bound
        item["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
        return item

    def drawn_pictures(self, rect, icon, text=None):
        """{on, off} pictures of a shaded button face (the MpcKit look) with an icon, and optional text beside it. `icon` is a key of ICONS (drawn here) or an MpcKit
        icon name ("trash", "power", ...: its ghost art is pasted)."""
        from PIL import Image, ImageDraw
        w, h = rect[2], rect[3]
        art = self.bt._style_size("button.art")
        scale = art["scale"]
        measures = dict(art, **self.bt._style_size(f"button.size.{h}"))
        side = h * .62
        out = {}
        for state in ("off", "on"):
            face, pen = self.bt.shaded_box((w * scale, h * scale), radius=measures["radius"] * scale, frame=art["outline"] * scale, active=state == "on")
            colour = self.bt._style_color("radio.active.text" if state == "on" else "text.icon")
            slot = h if text else w   # the icon sits in a square slot at the left, or centred in the whole face
            ix, iy = (slot - side) / 2 * scale, (h - side) / 2 * scale
            if icon in ICONS:
                ICONS[icon](pen, ix, iy, side * scale, colour, max(2, round(side * scale * .085)))
            else:
                ghost = self.bt.action_art(icon=icon, height=h, look="ghost", colour=colour).resize((round(h * scale), round(h * scale)))
                face.alpha_composite(ghost, (round((slot - h) / 2 * scale), 0))
            if text:
                font = self.button_font(measures["font"] * scale)
                pen.text(((h + w) / 2 * scale, h * scale / 2), text, font=font, fill=colour, anchor="mm")
            out[state] = face.resize((w, h), Image.Resampling.LANCZOS)
        stem = f"btn_drawn_{icon}_{re.sub('[^a-z0-9]+', '_', (text or '').lower()).strip('_')}_{w}x{h}"
        return {"on": (f"{stem}_on.png", out["on"]), "off": (f"{stem}_off.png", out["off"])}

    def drawn_button(self, rect, handle, icon, text=None, name=None, momentary=False, index=1, count=1):
        """A picture button whose face is an icon (and text): the icons MpcKit lacks are drawn by `ICONS`. The text must fit: width >= height + text width."""
        pictures = self.drawn_pictures(rect, icon, text)
        self.bt.write_pictures(self.stage, pictures)
        item = self.bt.button(name or text or icon, list(rect), pictures["on"][0], pictures["off"][0], index, count)
        item["componentData"]["data"]["handleName"] = f"ResetOnGestureEnd/{handle}" if momentary else handle
        item["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
        return item

    def flat_pictures(self, rect, icon=None, text=None, stem=None):
        """{on, off} pictures of a button that sits inside a joined frame: off is transparent (the frame is the face), on is the active cyan box. The face shows an icon
        (key of ICONS) and / or a centred text."""
        from PIL import Image, ImageDraw
        w, h = rect[2], rect[3]
        art = self.bt._style_size("button.art")
        scale = art["scale"]
        measures = dict(art, **self.bt._style_size(f"button.size.{h}"))
        side = h * .62
        out = {}
        for state in ("off", "on"):
            if state == "on":
                face, pen = self.bt.shaded_box((w * scale, h * scale), radius=measures["radius"] * scale, frame=art["outline"] * scale, inset=2 * scale, active=True)
            else:
                face = Image.new("RGBA", (w * scale, h * scale))
                pen = ImageDraw.Draw(face)
            colour = self.bt._style_color("radio.active.text" if state == "on" else "text.icon")
            if icon:
                ICONS[icon](pen, (w - side) / 2 * scale, (h - side) / 2 * scale, side * scale, colour, max(2, round(side * scale * .085)))
            if text:
                pen.text((w * scale / 2, h * scale / 2), text, font=self.button_font(measures["font"] * scale), fill=colour, anchor="mm")
            out[state] = face.resize((w, h), Image.Resampling.LANCZOS)
        stem = stem or f"btn_flat_{icon or 'text'}_{re.sub('[^a-z0-9]+', '_', (text or '').lower()).strip('_')}_{w}x{h}"
        return {"on": (f"{stem}_on.png", out["on"]), "off": (f"{stem}_off.png", out["off"])}

    def flat_button(self, rect, handle, icon=None, text=None, name=None, momentary=False, index=1, count=1):
        pictures = self.flat_pictures(rect, icon, text)
        self.bt.write_pictures(self.stage, pictures)
        item = self.bt.button(name or text or icon, list(rect), pictures["on"][0], pictures["off"][0], index, count)
        item["componentData"]["data"]["handleName"] = f"ResetOnGestureEnd/{handle}" if momentary else handle
        item["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
        return item

    def picture_entry(self, name, filename, rect, extra=None):
        data = {"version": 2, "imageType": "Regular", "colour": "0", "image": filename} if extra is None else extra   # v2: the shape every proven skin uses
        return self.entry(name, "Image", data, rect, hide=False)

    def group_frame(self, rect, cells, name):
        """The shared shaded frame of a joined button group (cells = number of equal cells; a keyline between them), as one picture under the flat buttons."""
        from PIL import Image
        w, h = rect[2], rect[3]
        art = self.bt._style_size("button.art")
        scale = art["scale"]
        measures = dict(art, **self.bt._style_size(f"button.size.{h}"))
        face, pen = self.bt.shaded_box((w * scale, h * scale), radius=measures["radius"] * scale, frame=art["outline"] * scale)
        line = tuple(self.bt._style_rgb("button.gradient.border"))
        for k in range(1, cells):
            pen.line((w * scale * k / cells, 3 * scale, w * scale * k / cells, (h - 3) * scale), fill=line, width=art["outline"] * scale)
        filename = f"btn_group_{w}x{h}_{cells}.png"
        face.resize((w, h), Image.Resampling.LANCZOS).save(self.stage / filename)
        return self.picture_entry(name, filename, rect)

    def joined(self, x, y, w, h, cells, name):
        """(frame entry, [cell rects]) of a joined group of `cells` equal buttons."""
        cell = w // cells
        return self.group_frame((x, y, cell * cells, h), cells, name), [(x + i * cell, y, cell, h) for i in range(cells)]

    def checkbox(self, rect, handle, text, name):
        """A checkbox with its caption (the Brickwall toggle of the design): the box is empty when off, cyan with a tick when on."""
        from PIL import Image, ImageDraw
        w, h = rect[2], rect[3]
        scale = 4
        box = h * .72
        pictures = {}
        for state in ("off", "on"):
            face = Image.new("RGBA", (w * scale, h * scale))
            pen = ImageDraw.Draw(face)
            left, top = 4 * scale, (h - box) / 2 * scale
            if state == "on":
                pen.rounded_rectangle((left, top, left + box * scale, top + box * scale), radius=5 * scale, fill=self.bt._style_color("accent.cyan"))
                tick = [(left + box * scale * k, top + box * scale * v) for k, v in ((.24, .52), (.43, .72), (.78, .28))]
                pen.line(tick, fill=self.bt._style_color("radio.active.text"), width=3 * scale, joint="curve")
            else:
                pen.rounded_rectangle((left, top, left + box * scale, top + box * scale), radius=5 * scale, fill=self.bt._style_color("button.gradient.top"),
                                      outline=self.bt._style_color("button.gradient.border"), width=2 * scale)
            pen.text((left + box * scale + 12 * scale, h * scale / 2), text, font=self.button_font(15 * scale), fill=self.bt._style_color("text.icon"), anchor="lm")
            pictures[state] = face.resize((w, h), Image.Resampling.LANCZOS)
        stem = f"btn_check_{re.sub('[^a-z0-9]+', '_', text.lower())}_{w}x{h}"
        pics = {s: (f"{stem}_{s}.png", pictures[s]) for s in ("on", "off")}
        self.bt.write_pictures(self.stage, pics)
        item = self.bt.button(name, list(rect), pics["on"][0], pics["off"][0], 1, 1)
        item["componentData"]["data"]["handleName"] = handle
        item["bounds"].update(acceptsHWFocus="Yes", showWhenDataModelInvalid="Hide")
        return item

    def pill(self, rect, handle, name):
        """The "BAND n" pill: a film strip with one frame per band (24), outline and soft inner glow in that band's BandPalette.def colour, bound to selected_band."""
        from PIL import Image, ImageDraw, ImageFilter
        w, h = rect[2], rect[3]
        scale = 4
        size = (w * scale, h * scale)
        box = (0, 0, w * scale - 1, h * scale - 1)
        radius = h * scale // 2
        strip = Image.new("RGBA", (w, h * CHIP_BANDS))
        surface = self.style.rgba("surface.control")
        for band in range(CHIP_BANDS):
            rgb = band_colour(band)[1]
            colour = ((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255)
            body, glow, ring, mask = Image.new("RGBA", size), Image.new("RGBA", size), Image.new("RGBA", size), Image.new("L", size)
            ImageDraw.Draw(body).rounded_rectangle(box, radius=radius, fill=surface)
            ImageDraw.Draw(glow).rounded_rectangle(box, radius=radius, outline=colour + (200,), width=5 * scale)
            ImageDraw.Draw(ring).rounded_rectangle(box, radius=radius, outline=colour + (255,), width=2 * scale)
            ImageDraw.Draw(mask).rounded_rectangle(box, radius=radius, fill=255)
            face = Image.alpha_composite(Image.alpha_composite(body, glow.filter(ImageFilter.GaussianBlur(4 * scale))), ring)
            face.putalpha(Image.composite(face.getchannel("A"), Image.new("L", size, 0), mask))
            strip.paste(face.resize((w, h), Image.Resampling.LANCZOS), (0, band * h))
        strip.save(self.stage / "eq_band_pills.png")
        return self.entry(name, "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "eq_band_pills.png", "numFrames": CHIP_BANDS, "handleName": handle},
                          rect, hide=False)

    def list_key(self, handle):
        # The opener embeds the list ID, so even identical dropdown sizes
        # and targets on two tabs must not share a definition.
        return f"list_{self.list_id(handle)}"

    def list_id(self, handle):
        """A panel belongs to one tab. Reusing its ID would cover the next tab's markers before a tab change could be detected."""
        key = (self.tab_index, handle)
        if key not in self.lists:
            if len(self.lists) >= LIST_STEPS - 1:
                raise ValueError("more dropdowns than LIST_STEPS - 1 lists")
            self.lists[key] = len(self.lists) + 1
        return self.lists[key]

    def open_button(self, handle, w, h):
        """The transparent Button over a dropdown: step k of LIST_STEPS of the view_list flag opens list k (the in-page panel is gated on it)."""
        from components.native.button.button import TRANSPARENT_HIT, write_transparent_hit
        write_transparent_hit(self.stage)
        data = {"version": 2, "onImage": TRANSPARENT_HIT, "offImage": TRANSPARENT_HIT, "buttonId": self.list_id(handle), "numButtonsInGroup": LIST_STEPS,
                "handleName": "Open", "gestureBehaviour": "Instant"}
        # Only the dropdown itself takes hardware focus. The wheel edits its choice, never the transient list ID.
        return self.entry("open", "Button", data, (0, 0, w, h), hide=True)

    def finish_dropdown(self, definition, handle, w, h):
        from components.style import focus_ring_data
        focus = self.entry("focus", "Focus", focus_ring_data(), (0, 0, w, h), hide=False)
        focus["bounds"]["whenVisible"] = "WhenFocussed"
        definition["componentsData"].extend([focus, self.open_button(handle, w, h)])
        return definition

    def studio_dropdown(self, w, h):
        # Studio uses the full cell face and its matching chevron. The 36 px
        # reference input uses the compact 32 px recipe at its existing size.
        size = f"selector.dropdown.size.{32 if h == 36 else h}"
        return self.selector.dropdown_definition(w, h, actions=[], skins_dir=self.stage, size=size)

    def panel_definition(self, texts, handle):
        """Native choice rows and a direct dismiss target over the current row."""
        from components.native.button.button import TRANSPARENT_HIT, write_transparent_hit
        write_transparent_hit(self.stage)
        count, row_h, col_w, top = len(texts), 46, 300, 124
        columns = -(-count // ROWS_PER_COLUMN)
        if count < 2 or columns * col_w + 8 >= 1280:
            raise ValueError(f"choice list must leave space to dismiss it, got {count} rows")
        close = {"version": 2, "onImage": TRANSPARENT_HIT, "offImage": TRANSPARENT_HIT, "buttonId": 0, "numButtonsInGroup": LIST_STEPS, "handleName": "Flag", "gestureBehaviour": "Instant"}
        parts = [self.entry("close", "Button", close, (0, 0, 1280, 800), hide=False),
                 self.entry("drawer", "Image", {"version": 2, "imageType": "Regular", "colour": self.argb("surface.canvas"), "image": ""}, (0, 110, columns * col_w + 8, 628), hide=False)]
        for i, text in enumerate(texts):
            rect = (4 + (i // ROWS_PER_COLUMN) * col_w, top + (i % ROWS_PER_COLUMN) * row_h, col_w, row_h)
            parts.append(self.label((rect[0] + 16, rect[1], rect[2] - 24, rect[3]), text, 18, "text.value", name=f"row {i + 1} text", remap=False))
            tap = {"version": 2, "onImage": TRANSPARENT_HIT, "offImage": TRANSPARENT_HIT, "buttonId": i, "numButtonsInGroup": count, "handleName": "Data", "gestureBehaviour": "Instant"}
            parts.append(self.entry(f"row {i + 1}", "Button", tap, rect, focus="Yes", hide=False))
            # The host can suppress a radio write when the choice is unchanged.
            dismiss_current = self.entry(f"dismiss current row {i + 1}", "Button", dict(close), rect)
            parts += self.visible_when([dismiss_current], handle, i, count)
        clear = {"version": 1, "colour": "0", "image": ""}
        return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)}, "ignoreMousePresses": True,
                "disableCoarseDataWheel": False, "componentsData": parts}

    def list_panels(self):
        """One panel instance per list of the page, last on the tab: tab y -110 so the drawer keeps screen coordinates; shown only while the flag is at step k."""
        out = []
        for (tab, handle), k in self.lists.items():
            if tab != self.tab_index:
                continue
            key = f"eq list panel {k}"
            self.defs[key] = self.panel_definition(self.choices[handle], handle)
            entry = self.entry(f"list {k}", key, {"version": 1, "handleName": "Data"}, (0, -110, 1280, 800), [("Data", handle), ("Flag", self.flag)], focus="No")
            out += self.visible_when([entry], self.flag, k, LIST_STEPS)
        return out

    def filter_dropdown(self, rect, handle, types, name):
        """The filter-type dropdown with the response icon of the chosen type at its left: a film strip (one frame per type, drawn by FILTER_ICONS) bound to the same parameter."""
        from PIL import Image, ImageDraw
        w, h = rect[2], rect[3]
        key = f"eqDropdown_{w}x{h}_filter_{self.list_key(handle)}"
        if key not in self.defs:
            definition = self.studio_dropdown(w, h)
            value = next(c for c in definition["componentsData"] if c["componentData"]["type"] == "Label")
            value["componentData"]["data"]["textStyle"]["justification"] = "left verticallyCentred"
            value["bounds"]["bounds"] = f"54 {h * .2:.0f} {w - 90} {h * .6:.0f}"
            self.defs[key] = self.finish_dropdown(definition, handle, w, h)
        side, scale = 34, 4
        strip = Image.new("RGBA", (side, side * len(types)))
        colour = self.bt._style_color("text.icon")
        for i, kind in enumerate(types):
            frame = Image.new("RGBA", (side * scale, side * scale))
            _curve(ImageDraw.Draw(frame), 0, 0, side * scale, colour, 3 * scale, FILTER_ICONS[kind])
            strip.paste(frame.resize((side, side), Image.Resampling.LANCZOS), (0, i * side))
        strip.save(self.stage / "eq_filter_icons.png")
        icon = self.entry("filter type icon", "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "eq_filter_icons.png", "numFrames": len(types),
                                                        "handleName": handle}, (rect[0] + 12, rect[1] + (h - side) // 2, side, side), hide=False)
        return [self.entry(name, key, {"version": 1, "handleName": "Data"}, rect, [("Data", handle), ("Open", self.flag)], focus="Yes"), icon]

    def captioned_dropdown(self, rect, handle, caption, name):
        """A dropdown of the design: a small caption above the value (Range / Zoom). The caption is a label inside the dropdown definition."""
        w, h = rect[2], rect[3]
        key = f"eqDropdown_{w}x{h}_{re.sub('[^a-z0-9]+', '_', caption.lower())}_{self.list_key(handle)}"
        if key not in self.defs:
            definition = self.studio_dropdown(w, h)
            value = next(c for c in definition["componentsData"] if c["componentData"]["type"] == "Label")
            value["componentData"]["data"]["textStyle"]["font"]["height"] = self.font(15)
            value["componentData"]["data"]["textStyle"]["justification"] = "left verticallyCentred"
            value["bounds"]["bounds"] = f"12 {h * .42:.0f} {w - 44} {h * .5:.0f}"
            definition["componentsData"].append(self.label((12, 3, w - 44, int(h * .4)), caption, 13, "text.caption", "left verticallyCentred", name=caption + " caption", remap=False))
            self.defs[key] = self.finish_dropdown(definition, handle, w, h)
        return self.entry(name, key, {"version": 1, "handleName": "Data"}, rect, [("Data", handle), ("Open", self.flag)], focus="Yes")

    def radio(self, x, y, widths, texts, handle, height=32, gap=4):
        items = []
        for i, (w, t) in enumerate(zip(widths, texts)):
            w = self.fit_width("radio", t, w, height)
            items.append(self.picture_button((x, y, w, height), handle, t, variant="radio", index=i, count=len(texts), name=f"{t} {i}"))
            x += w + gap
        return items

    @staticmethod
    def visible_when(components, handle, index, count, last=None):
        """Show at one step or an inclusive run of steps (SDK ui-reference 7.4)."""
        gate = (f"IndexedEnabling/{index}/{count}/{handle}" if last is None or index == last
                else f"RangedEnabling/{index}/{last}/{count}/{handle}")
        for c in components:
            c["bounds"]["version"] = 2
            c["bounds"].setdefault("additionalInvalidatingHandles", []).append(gate)
        return components

    def dropdown(self, rect, handle, name="dropdown"):
        w, h = rect[2], rect[3]
        key = f"eqDropdown_{w}x{h}_{self.list_key(handle)}"
        if key not in self.defs:
            definition = self.studio_dropdown(w, h)
            value = next(c for c in definition["componentsData"] if c["componentData"]["type"] == "Label")
            available = int(value["bounds"]["bounds"].split()[2]) - 4
            font = value["componentData"]["data"]["textStyle"]["font"]
            em = round(self.style.native_font_em(font["height"]))
            while max(self.bt.regular(em).getlength(text) for text in self.choices[handle]) > available:
                em -= 1
            font["height"] = self.font(em)
            self.defs[key] = self.finish_dropdown(definition, handle, w, h)
        return self.entry(name, key, {"version": 1, "handleName": "Data"}, rect, [("Data", handle), ("Open", self.flag)], focus="Yes")


# ---------------------------------------------------------------- pages
CHIPS_PER_PAGE = 18   # HostView.h chipsPerPage; chipBands is 24
CHIP_BANDS = 24
CHIP_X0, CHIP_PITCH, CHIP_GAP = 68, 46, 26
PHASE_QUALITY_WIDTH = 190


def chip_slots(page):
    """[(band index, slot position, gap before)] of a chip page, the rule of HostView.h chipShown: page 0 = bands 1 - 18 then 24, page 1 = band 1 then 7 - 24; the 26 px gap holds the "..." caption."""
    bands = list(range(CHIPS_PER_PAGE)) + [CHIP_BANDS - 1] if page == 0 else [0] + list(range(CHIP_BANDS - CHIPS_PER_PAGE, CHIP_BANDS))
    gap_after = CHIPS_PER_PAGE if page == 0 else 1   # number of chips before the "..." gap
    return [(band, pos, CHIP_GAP if pos == gap_after else 0) for pos, band in enumerate(bands)]


def chips_row(kit, host, y):
    """The band chip row of the design: [<] 18 numbered chips, "...", the end chip, [>], Add and Delete. Two pages (host parameter chip_page, shown by IndexedEnabling; page 0:
    bands 1 - 18 and 24, page 1: band 1 and 7 - 24; the arrows are momentary act_chip_prev / act_chip_next and the plugin moves the page with the selected band). Every chip is a
    radio step over selected_band with a 2-frame colour bar under it that follows the band's enabled parameter; the bar colour is the row of BandPalette.def (the overlay's colour)."""
    from PIL import Image
    parts = [kit.picture_button((20, y - 4, 40, 40), host.p("act_chip_prev"), icon="move_left", name="bands previous", momentary=True)]
    pages = [[], []]
    for page in range(2):
        shift = 0
        for band, pos, gap in chip_slots(page):
            shift += gap
            x = CHIP_X0 + pos * CHIP_PITCH + shift
            if gap:
                pages[page].append(kit.label((x - gap, y, gap, 32), "...", 16, "text.caption", "horizontallyCentred verticallyCentred", name="more bands"))
            # First and last stay at the same position on both pages.
            shared = band in (0, CHIP_BANDS - 1)
            if shared and page:
                continue
            row = parts if shared else pages[page]
            row.append(kit.picture_button((x, y, 42, 32), host.selected("band"), str(band + 1), variant="radio", index=band, count=CHIP_BANDS, name=f"band {band + 1}"))
            _, rgb, name = band_colour(band)
            strip = kit.stage / f"eq_band_bar_{name}.png"
            if not strip.exists():
                image = Image.new("RGBA", (42, 8))
                image.paste(((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255), (0, 5, 42, 8))
                strip_image = Image.new("RGBA", (42, 16))
                strip_image.paste(Image.new("RGBA", (42, 8)), (0, 0))
                strip_image.paste(image, (0, 8))
                strip_image.save(strip)
            row.append(kit.entry(f"band {band + 1} enabled", "Image",
                                         {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": f"eq_band_bar_{name}.png", "numFrames": 2,
                                          "handleName": host.p(f"b{band + 1}_enabled")}, (x, y + 33, 42, 4), hide=True))
    for page in range(2):
        parts += kit.visible_when(pages[page], host.p("chip_page"), page, 2)
    parts += [kit.picture_button((CHIP_X0 + 19 * CHIP_PITCH + CHIP_GAP + 6, y - 4, 40, 40), host.p("act_chip_next"), icon="move_right", name="bands next", momentary=True),
              kit.drawn_button((1030, y - 4, 100, 40), host.p("act_band_add"), "plus", "Add", name="add band", momentary=True),
              kit.drawn_button((1138, y - 4, 122, 40), host.p("act_band_delete"), "trash", "Delete", name="delete band", momentary=True)]
    return parts


def band_readout(kit, host, y, x=20):
    return [kit.label((x, y, 62, 32), "BAND", 16, "text.caption"),
            kit.value((x + 66, y, 52, 32), host.selected("band"), 26, "accent.cyan", name="selected band"),
            kit.value((x + 130, y, 200, 32), host.selected("frequencyHz"), 20, "text.value", name="selected frequency"),
            kit.value((x + 340, y, 220, 32), host.selected("filterType"), 20, "text.caption", name="selected filter")]


def bind_eq_panel_to_slots(host, components):
    """Keep the EQ panel on stable handles when the native host changes bands."""
    from copy import deepcopy

    fields = ("filterType", "frequencyHz", "gainDb", "q", "flatTiltSlope")
    names = {"band number", "filter type", "filter type icon", "Freq dial", "Freq value",
             "Gain dial", "Gain value", "Q dial", "Q value", "Tilt Slope dial", "Tilt Slope value"}
    selector = host.selected("band")
    slots = [{host.selected(field): host.p(f"b{slot + 1}_{field}") for field in fields}
             for slot in range(CHIP_BANDS)]
    result = []
    for component in components:
        original_name = component["componentData"]["name"]
        if original_name not in names:
            result.append(component)
            continue
        for slot, handles in enumerate(slots):
            part = deepcopy(component)
            component_data = part["componentData"]
            component_data["name"] = f"{original_name} band {slot + 1}"
            data = component_data["data"]
            if original_name == "band number":
                data.update(type="Text", text=str(slot + 1), handleName="Data")
                part["handle remapping"]["map"] = [{"key": "Data", "value": "Parameter 0"}]
            else:
                data["handleName"] = handles.get(data["handleName"], data["handleName"])
                for mapping in part["handle remapping"]["map"]:
                    mapping["value"] = handles.get(mapping["value"], mapping["value"])
            bounds = part["bounds"]
            bounds["version"] = 2
            gates = bounds.setdefault("additionalInvalidatingHandles", [])
            for i, gate in enumerate(gates):
                prefix, _, handle = gate.rpartition("/")
                if handle in handles:
                    gates[i] = f"{prefix}/{handles[handle]}"
            gates.append(f"IndexedEnabling/{slot}/{CHIP_BANDS}/{selector}")
            result.append(part)
    return result


def view_switch(kit, x, y, widths, texts, name):
    """Two UI-only views of one page (SDK ui-reference 7.3): a radio over Local/N/<name> and `shown(i, parts)` for the parts of view i."""
    handle = f"Local/{len(texts)}/{name}"
    return kit.radio(x, y, widths, texts, handle, height=32), (lambda i, parts: kit.visible_when(parts, handle, i, len(texts)))


def page_eq(kit, host):
    c = []
    c += [kit.picture_button((20, 12, 56, 40), f"Invert/{host.page('OUTPUT', 'bypass')}", icon="power", name="power")]
    # Toolbar of the design (revised.png): joined frames for undo / redo, A B + swap, spectrum / keyboard and zoom out / in (one shaded frame picture under flat buttons),
    # EQ Sketch, fullscreen, the overflow (three dots) popup and the captioned Range and Zoom dropdowns. Actions are momentary (the plugin clears the flag);
    # the view toggles are host parameters the plugin publishes to the overlay (HostView.h).
    frame, (undo, redo) = kit.joined(107, 12, 104, 40, 2, "undo redo frame")
    c += [frame, kit.flat_button(undo, host.p("act_undo"), "undo", name="undo", momentary=True), kit.flat_button(redo, host.p("act_redo"), "redo", name="redo", momentary=True)]
    frame, (slot_a, slot_b, swap) = kit.joined(223, 12, 156, 40, 3, "ab frame")
    c += [frame] + [kit.flat_button(rect, host.p("ab_slot"), text=label, name=f"slot {label}", index=i, count=2) for i, (rect, label) in enumerate(zip((slot_a, slot_b), host.choices["ab_slot"]))]
    c += [kit.flat_button(swap, host.p("act_ab_copy"), "swap", name="copy ab", momentary=True)]
    frame, (spectrum, keys) = kit.joined(405, 12, 104, 40, 2, "spectrum keys frame")
    c += [frame, kit.flat_button(spectrum, host.p("view_spectrum"), "spectrum", name="spectrum"), kit.flat_button(keys, host.p("view_keys"), "keys", name="keyboard")]
    c += [kit.drawn_button((521, 12, 140, 40), host.p("view_sketch"), "sketch", "EQ Sketch", name="eq sketch")]
    more = "Local/2/toolbarMore"
    frame, (zoom_out, zoom_in) = kit.joined(705, 12, 104, 40, 2, "zoom frame")
    c += kit.visible_when([frame, kit.flat_button(zoom_out, host.p("act_zoom_out"), "zoom_out", name="zoom out", momentary=True),
                           kit.flat_button(zoom_in, host.p("act_zoom_in"), "zoom_in", name="zoom in", momentary=True),
                           kit.drawn_button((833, 12, 48, 40), host.p("view_fullscreen"), "fullscreen", name="fullscreen")], more, 0, 2)   # hidden while the wide overflow panel covers them
    # The overflow popup (UI-only Local/2/toolbarMore): while open, a native panel replaces the Range / Zoom dropdowns with piano snap and multi-select; the dots button
    # toggles it. The panel stays inside the toolbar strip because the graph below it is the GPU overlay, which paints above every native component.
    c += kit.visible_when([kit.captioned_dropdown((960, 12, 150, 40), host.p("view_range"), "Range", "range"),
                           kit.captioned_dropdown((1120, 12, 140, 40), host.p("view_zoom"), "Zoom", "zoom")], more, 0, 2)
    # Multi lives beside Split unless fullscreen hides the band strip.
    full_multi = kit.drawn_button((802, 12, 90, 40), host.p("view_multi"), "layers", "Multi", name="multi select")
    kit.visible_when([full_multi], host.p("view_fullscreen"), 1, 2)
    # The dots button is added after the panel so that it stays on top and closes it.
    c += kit.visible_when(kit.panel_parts((700, 6, 560, 48)) + [kit.drawn_button((708, 12, 90, 40), host.p("view_piano"), "keys", "Snap", name="piano snap"),
                                                                 full_multi,
                                                                 kit.dropdown((944, 12, 80, 40), host.p("view_scale_root"), "scale root"),
                                                                 kit.dropdown((1032, 12, 220, 40), host.p("view_scale"), "scale")], more, 1, 2)
    c += [kit.drawn_button((897, 12, 40, 40), more, "dots", name="more")]
    below = len(c)   # everything from here on is hidden while the graph is fullscreen (the toolbar stays)
    # The graph (overlay region y 164..474 on screen) starts right under the toolbar; the band readout lives in the panel (revised.png).
    c += chips_row(kit, host, 368)
    c += kit.panel_parts((20, 414, 1240, 210))
    # Band panel of the design: power / solo / duplicate icon column, the "BAND n" pill with the routing dropdown, the filter type with its response icon, the three dials, the
    # slope dropdown with the Brickwall checkbox, and Split beside Multi.
    c += [kit.picture_button((38, 424, 40, 40), host.selected("enabled"), icon="power", name="band power"),
          kit.drawn_button((38, 470, 40, 40), host.p("selected_solo"), "solo", name="solo"),
          kit.drawn_button((38, 516, 40, 40), host.p("act_band_duplicate"), "duplicate", name="duplicate", momentary=True)]
    c += [kit.pill((100, 426, 118, 34), host.selected("band"), "band pill"), kit.label((112, 426, 52, 34), "BAND", 14, "text.caption"),
          kit.value((166, 426, 44, 34), host.selected("band"), 26, "accent.cyan", "left verticallyCentred", "band number")]
    c += [kit.label((100, 470, 110, 22), "ROUTING", 14), kit.dropdown((100, 494, 150, 40), host.selected("placement"), "routing")]
    c += [kit.label((276, 422, 240, 22), "FILTER TYPE", 14)] + kit.filter_dropdown((276, 446, 240, 48), host.selected("filterType"), binding_names(r"types"), "filter type")
    c += kit.dial(560, 422, 84, host.selected("frequencyHz"), "Freq", "UniPolar", "accent.cyan", 140)
    c += kit.dial(760, 422, 84, host.selected("gainDb"), "Gain", "BiPolar", "accent.cyan", 140)
    types = binding_names(r"types")
    flat_tilt = types.index("FlatTilt")
    c += kit.visible_when(kit.dial(960, 422, 84, host.selected("q"), "Q", "UniPolar", "accent.cyan", 140),
                          host.selected("filterType"), 0, len(types), flat_tilt - 1)
    c += kit.visible_when(kit.dial(960, 422, 84, host.selected("flatTiltSlope"), "Tilt Slope", "BiPolar", "accent.cyan", 140),
                          host.selected("filterType"), flat_tilt, len(types))
    # Phase design (stopped-only settings: the host parameter is the request, the plugin applies it at the next stop and shows it in `settings state`).
    c += [kit.label((100, 580, 56, 24), "PHASE", 14), kit.dropdown((158, 572, 140, 40), host.p("phase_mode"), "phase mode"),
          kit.label((310, 580, 50, 24), "TAPS", 14), kit.dropdown((362, 572, PHASE_QUALITY_WIDTH, 40), host.p("phase_quality"), "phase taps")]
    # Selected-band slope on the 3 dB/oct grid (fractional values and Brickwall need the linear-phase design), split and the band-list actions.
    c += [kit.label((1080, 422, 150, 22), "SLOPE", 14), kit.dropdown((1080, 446, 170, 44), host.selected("cutSlopeFine"), "slope")]
    c += [kit.checkbox((1080, 494, 170, 32), host.p("selected_cutMode"), "Brickwall", "brickwall")]
    c += kit.radio(1080, 530, (82, 82), host.choices["split_mode"], host.p("split_mode"))
    c += [kit.drawn_button((1080, 572, 82, 40), host.p("act_band_split"), "split", "Split", name="split", momentary=True),
          kit.drawn_button((1168, 572, 82, 40), host.p("view_multi"), "layers", "Multi", name="multi")]
    # Applied latency / stopped-only settings state (it left the chip row, which the 18 chips fill).
    c += [kit.label((574, 580, 40, 24), "LAT", 14), kit.value((614, 572, 400, 40), host.p("adv_state"), 16, "accent.cyan", "left verticallyCentred", "settings state")]
    kit.visible_when(c[below:], host.p("view_fullscreen"), 0, 2)
    return bind_eq_panel_to_slots(host, c)


def page_dynamic(kit, host):
    c = band_readout(kit, host, 16)
    switch, shown = view_switch(kit, 620, 16, (170, 220), ("Dynamic EQ", "Spectral Dynamics"), "dynamicView")
    c += switch
    c += [kit.value((1050, 12, 190, 40), host.p("adv_state"), 18, "accent.cyan", name="settings state")]
    c += chips_row(kit, host, 368)
    c += kit.panel_parts((20, 414, 1240, 210))
    # View 0: the selected band's dynamic EQ (engine setters; one host parameter per slot, aliased by selected_dynamic_*), then the sidechain.
    eq = [kit.label((38, 444, 140, 22), "DYNAMIC", 14)] + kit.radio(38, 468, (74, 90), ("Bypass", "On"), host.selected("dynamic_enabled"))
    specs = [("Threshold", "dynamic_thresholdDb", "UniPolar"), ("Range", "dynamic_rangeDb", "BiPolar"), ("Ratio", "dynamic_ratio", "UniPolar"),
             ("Knee", "dynamic_kneeDb", "UniPolar"), ("Attack", "dynamic_attackMs", "UniPolar"), ("Release", "dynamic_releaseMs", "UniPolar")]
    for i, (caption, key, polarity) in enumerate(specs):
        eq += kit.dial(250 + i * 118, 424, 64, host.selected(key), caption, polarity, "accent.cyan", 112)
    eq += [kit.label((38, 516, 140, 22), "MODE", 14)] + kit.radio(38, 546, (100, 90), host.choices["selected_dynamic_mode"], host.p("selected_dynamic_mode"))
    eq += [kit.label((270, 560, 140, 22), "DETECT", 14)] + kit.radio(270, 584, (70, 70), host.choices["selected_dynamic_detector"], host.p("selected_dynamic_detector"))
    eq += [kit.label((450, 560, 140, 22), "TRIGGER", 14)] + kit.radio(450, 584, (100, 80), host.choices["selected_dynamic_trigger"], host.p("selected_dynamic_trigger"))
    eq += [kit.picture_button((690, 584, 150, 32), host.p("selected_dynamic_autoTiming"), "AUTO TIMING", variant="radio", name="auto timing"),
           kit.picture_button((850, 584, 190, 32), host.p("selected_dynamic_autoThreshold"), "AUTO THRESHOLD", variant="radio", name="auto threshold"),
           kit.picture_button((1060, 584, 100, 32), host.p("selected_solo"), "SOLO", variant="radio", name="solo")]
    # Sidechain (internal only: the MPC SDK gives an effect exactly two audio inputs and no sidechain bus, framework/mpc_plugin.h ProcessContext).
    eq += kit.dial(960, 424, 64, host.selected("dynamic_hpf"), "SC HPF", "UniPolar", "accent.cyan", 112)
    eq += kit.dial(1075, 424, 64, host.selected("dynamic_lpf"), "SC LPF", "UniPolar", "accent.cyan", 112)
    eq += [kit.picture_button((1168, 500, 90, 40), host.p("sidechain_listen"), "LISTEN", name="listen")]
    c += shown(0, eq)
    # View 1: spectral dynamics (stopped-only FFT size; the thresholds are live).
    sp = [kit.label((38, 444, 140, 22), "SPECTRAL", 14)] + kit.radio(38, 468, (74, 90), ("Bypass", "On"), host.p("spectral_enabled"))
    sp += [kit.label((38, 516, 140, 22), "PROCESSING", 14)] + kit.radio(38, 546, (100, 90), ("Manual", "Auto"), host.p("spectral_autoTiming"))
    specs = [("Spectral thr", "spectral_thresholdDb", "BiPolar"), ("Range", "spectral_rangeDb", "BiPolar"), ("Density", "spectral_density", "UniPolar"),
             ("Tilt", "spectral_tilt", "BiPolar"), ("Attack", "spectral_attackMs", "UniPolar"), ("Release", "spectral_releaseMs", "UniPolar")]
    for i, (caption, ident, polarity) in enumerate(specs):
        sp += kit.dial(250 + i * 118, 424, 64, host.p(ident), caption, polarity, "accent.cyan", 112)
    sp += [kit.label((270, 560, 140, 22), "FFT SIZE", 14), kit.dropdown((270, 584, 130, 32), host.p("spectral_fft"), "spectral fft")]
    sp += [kit.picture_button((430, 584, 130, 32), host.p("spectral_autoThreshold"), "ADAPTIVE", variant="radio", name="adaptive"),
           kit.picture_button((570, 584, 150, 32), host.p("spectral_autoRange"), "AUTO RANGE", variant="radio", name="auto range"),
           kit.picture_button((730, 584, 150, 32), host.p("spectral_stereoLink"), "STEREO LINK", variant="radio", name="spectral stereo link")]
    c += shown(1, sp)
    return c


def page_stereo(kit, host):
    c = [kit.picture_button((20, 12, 56, 40), f"Invert/{host.page('OUTPUT', 'bypass')}", icon="power", name="power")]
    switch, shown = view_switch(kit, 100, 16, (110, 120), ("Global", "Per-Band"), "stereoView")
    c += switch
    c += kit.panel_parts((20, 404, 1240, 220), "STEREO PROCESSING")
    # Global view: width / balance / mid and side gain, mode, tools and the output monitor (OutputProcessing monitor: L, R, M, S on both channels).
    # The header power switch already owns the global bypass.
    g = [kit.label((38, 444, 160, 22), "MODE", 14)] + kit.radio(38, 490, (80, 80), ("Stereo", "Mono"), host.p("stereo_mono"))
    specs = [("Width", "width", "UniPolar"), ("Balance", "balance", "BiPolar"), ("Mid gain", "midGainDb", "BiPolar"), ("Side gain", "sideGainDb", "BiPolar")]
    for i, (caption, key, polarity) in enumerate(specs):
        g += kit.dial(300 + i * 150, 444, 80, host.page("STEREO", key), caption, polarity, "accent.cyan", 140)
    g += [kit.label((940, 440, 200, 22), "STEREO TOOLS", 14), kit.picture_button((940, 462, 210, 40), host.page("STEREO", "swap"), "SWAP L / R", name="swap")]
    g += [kit.label((940, 512, 200, 22), "MONITOR", 14)] + kit.radio(940, 534, (56, 44, 44, 44, 44), host.choices["stereo_monitor"], host.p("stereo_monitor"))
    c += shown(0, g)
    # Per-band view: the selected band's routing, split and the L+R link (selected band number is the Band dial).
    b = kit.dial(60, 440, 64, host.p("selected_band"), "Band", "UniPolar", "accent.cyan", 120)
    b += [kit.label((250, 440, 200, 22), "ROUTING", 14)] + kit.radio(250, 464, (90, 70, 70, 70, 70), ("Stereo", "Left", "Right", "Mid", "Side"), host.selected("placement"))
    b += [kit.label((250, 516, 200, 22), "SPLIT", 14)] + kit.radio(250, 540, (90, 90), host.choices["split_mode"], host.p("split_mode"))
    b += [kit.picture_button((470, 540, 140, 40), host.p("act_band_split"), "SPLIT", name="split", momentary=True)]
    b += [kit.label((700, 440, 200, 22), "SPLIT PAIR", 14)] + kit.radio(700, 464, (130, 110), ("Independent", "Linked"), host.p("stereo_link"))
    c += shown(1, b)
    return c


def page_output(kit, host):
    c = [kit.picture_button((20, 12, 56, 40), f"Invert/{host.page('OUTPUT', 'bypass')}", icon="power", name="power")]
    switch, shown = view_switch(kit, 100, 16, (110, 130), ("Main", "Advanced"), "outputView")
    c += switch
    # Processing latency reported to the host (read-only parameters written by the plugin) and the state of the requested settings.
    c += [kit.label((640, 12, 90, 40), "LATENCY", 14), kit.value((730, 12, 80, 40), host.p("adv_latency"), 18, "text.value", name="latency samples"),
          kit.label((812, 12, 40, 40), "smp", 14), kit.value((856, 12, 80, 40), host.p("adv_latency_ms"), 18, "text.value", name="latency ms"),
          kit.label((938, 12, 30, 40), "ms", 14), kit.value((1000, 12, 240, 40), host.p("adv_state"), 18, "accent.cyan", name="settings state")]
    main = kit.panel_parts((20, 404, 640, 220), "OUTPUT PROCESSING")
    specs = [("Input gain", host.page("OUTPUT", "inputGainDb"), "BiPolar"), ("Output gain", host.page("OUTPUT", "outputGainDb"), "BiPolar"),
             ("Balance", host.page("STEREO", "balance"), "BiPolar"), ("Gain Scale", host.p("out_gainScale"), "UniPolar")]
    for i, (caption, handle, polarity) in enumerate(specs):
        main += kit.dial(50 + i * 120, 444, 64, handle, caption, polarity, "accent.cyan", 112)
    main += [kit.picture_button((530, 470, 110, 40), host.page("OUTPUT", "polarity"), "POLARITY", name="polarity")]
    # Auto gain: Estimated (from the EQ response) or Measured (capture: switch Measure on, play, switch it off).
    main += [kit.picture_button((38, 568, 150, 40), host.p("out_autoGain"), "AUTO GAIN", name="auto gain")]
    main += kit.radio(200, 572, (110, 110), host.choices["out_autoGainMode"], host.p("out_autoGainMode"))
    main += [kit.picture_button((430, 568, 110, 40), host.p("out_autoGainCapture"), "MEASURE", name="measure"),
             kit.value((550, 568, 100, 40), host.p("out_autoGainDb"), 18, "text.value", name="auto gain value")]
    main += kit.panel_parts((680, 404, 580, 220))
    main += [kit.label((694, 418, 470, 24), "LIMITER", 16)]
    main += [kit.picture_button((1190, 404, 40, 40), host.p("limiter_enabled"), icon="power", name="limiter power")]
    specs = [("Threshold", "limiter_thresholdDb", "BiPolar"), ("Ceiling", "limiter_ceilingDb", "BiPolar"), ("Release", "limiter_releaseMs", "UniPolar"),
             ("Lookahead", "limiter_lookaheadMs", "UniPolar")]
    for i, (caption, ident, polarity) in enumerate(specs):
        main += kit.dial(710 + i * 135, 444, 64, host.p(ident), caption, polarity, "accent.cyan", 120)
    main += [kit.label((700, 566, 80, 22), "MODE", 14)] + kit.radio(700, 588, (130, 130), ("Sample Peak", "True Peak"), host.p("limiter_mode"))
    main += [kit.picture_button((1000, 588, 190, 32), host.p("limiter_channelLink"), "CHANNEL LINK", variant="radio", name="link")]
    c += shown(0, main)
    # Advanced view: stopped-only phase design, character, oversampling (anti-aliasing of the character stage) and the dither of the final quantization.
    adv = kit.panel_parts((20, 404, 600, 120), "PHASE PROCESSING")
    adv += kit.radio(38, 442, (112, 120, 112), host.choices["phase_mode"], host.p("phase_mode"))
    adv += [kit.dropdown((410, 442, PHASE_QUALITY_WIDTH, 40), host.p("phase_quality"), "phase quality")]
    adv += kit.panel_parts((630, 404, 240, 120), "CHARACTER")
    adv += kit.radio(646, 442, (64, 76, 64), host.choices["out_character"], host.p("out_character"))
    adv += kit.panel_parts((880, 404, 180, 120), "OVERSAMPLING")
    adv += kit.radio(896, 442, (48, 48, 48), host.choices["out_oversampling"], host.p("out_oversampling"))
    adv += kit.panel_parts((1070, 404, 190, 120), "DITHER")
    adv += kit.radio(1086, 442, (48, 56, 56), ("Off", "16", "24"), host.p("out_dither"))
    adv += kit.panel_parts((20, 532, 1240, 92), "PROCESSING LATENCY (SAMPLES / BREAKDOWN)")
    for i, (caption, ident) in enumerate((("Total", "adv_latency"), ("Total ms", "adv_latency_ms"), ("Phase", "adv_latency_phase"), ("Spectral", "adv_latency_spectral"),
                                          ("Oversampling", "adv_latency_character"), ("Limiter / other", "adv_latency_other"))):
        adv += [kit.label((38 + i * 200, 566, 190, 22), caption.upper(), 14), kit.value((38 + i * 200, 588, 190, 32), host.p(ident), 20, "text.value", "left verticallyCentred", caption)]
    c += shown(1, adv)
    return c


def page_analyzer(kit, host):
    modes = host.choices["analyzer_mode"]
    c = [kit.label((20, 12, 70, 40), "MODE", 14, "text.caption")]
    c += kit.radio(90, 16, (110, 80, 110, 100, 100, 140, 100), modes, host.p("analyzer_mode"), height=32)
    c.append(kit.picture_button((860, 12, 110, 40), host.p("analyzer_freeze"), "FREEZE", name="freeze"))
    c += kit.panel_parts((20, 64, 780, 300), "DISPLAY")
    # AnalyzerScene feeds the time views post-EQ samples, history the smoothed
    # post spectrum, RTA the unsmoothed power bins and Stereo Frequency a
    # separate mid/side FFT. Tilt, peak hold and compare affect Spectrum only.
    fft = (("FFT size", "fft_size"), ("Window", "window"))
    level = (("Range", "range"),)
    history = level + (("Smoothing", "smoothing"), ("Speed", "speed"))
    controls = {
        "Spectrum": (fft + (("Source", "source"), ("Compare", "compare")), level + (("Smoothing", "smoothing"), ("Tilt", "tilt"))),
        "RTA": (fft + (("Bands/oct", "rta_resolution"), ("Weighting", "rta_weighting")), level + (("RTA avg", "rta_average"),)),
        "Spectrogram": (fft + (("Palette", "palette"),), history),
        "Waterfall": (fft, history + (("Decay", "decay"), ("Depth", "angle"))),
        "Stereo Frequency": (fft, level),
        "Goniometer": ((), ()),
        "Waveform": ((), ()),
    }
    # Share a native control across adjacent modes only when its position,
    # caption and binding all match. Keep the published mode order intact.
    def shared(parts, column, slot, field, index):
        def matches(i):
            row = controls[modes[i]][column]
            return slot < len(row) and row[slot] == field
        if index and matches(index - 1):
            return
        last = index
        while last + 1 < len(modes) and matches(last + 1):
            last += 1
        c.extend(kit.visible_when(parts, host.p("analyzer_mode"), index, len(modes), last))

    for index, mode in enumerate(modes):
        menus, dials = controls[mode]
        parts = []
        if mode == "Spectrum":
            parts.append(kit.picture_button((980, 12, 130, 40), host.p("analyzer_hold"), "PEAK HOLD", name="hold"))
        if not menus:
            # These displays are fixed. Show their signal paths without
            # suggesting that the unrelated FFT controls change them.
            legend = "Horizontal: Side     Vertical: Mid" if mode == "Goniometer" else "Upper: Left     Lower: Right"
            parts += [kit.label((44, 158, 732, 34), "POST EQ", 18),
                      kit.label((44, 200, 732, 40), legend, 24, "text.value")]
        c += kit.visible_when(parts, host.p("analyzer_mode"), index, len(modes))
        for i, (caption, key) in enumerate(menus):
            x = 38 + i * 188
            shared([kit.label((x, 106, 176, 22), caption.upper(), 14),
                    kit.dropdown((x, 132, 176, 40), host.p("analyzer_" + key), caption.lower())],
                   0, i, menus[i], index)
        for i, (caption, key) in enumerate(dials):
            shared(kit.dial(78 + i * 148, 198, 72, host.p("analyzer_" + key), caption,
                            "BiPolar" if key == "tilt" else "UniPolar", "accent.cyan", 140),
                   1, i, dials[i], index)
    c += kit.panel_parts((820, 64, 440, 300), "EQ MATCH")
    c += [kit.picture_button((838, 100, 128, 40), host.p("match_capture_source"), "SOURCE", name="capture source", momentary=True),
          kit.picture_button((974, 100, 128, 40), host.p("match_capture_reference"), "REFERENCE", name="capture reference", momentary=True),
          kit.picture_button((1110, 100, 130, 40), host.p("match_generate"), "GENERATE", name="generate", momentary=True),
          kit.picture_button((838, 150, 128, 40), host.p("match_apply"), "APPLY", name="apply", momentary=True),
          kit.picture_button((974, 150, 128, 40), host.p("match_clear"), "CLEAR", name="clear", momentary=True)]
    c += [kit.label((1110, 150, 130, 20), "REF INPUT", 14), kit.dropdown((1110, 172, 130, 36), host.p("match_reference_input"), "reference input")]
    for i, (caption, ident) in enumerate((("Bands", "match_bands"), ("Smooth", "match_smoothing"), ("Amount", "match_amount"))):
        c += kit.dial(850 + i * 130, 226, 64, host.p(ident), caption, "UniPolar", "accent.cyan", 110)
    return c


PAGES = {"EQ": page_eq, "DYNAMIC": page_dynamic, "ANALYZER": page_analyzer, "STEREO": page_stereo, "OUTPUT": page_output}


def overlay_hooks(kit, host, tab, page, full=None):
    marker_files = {"EQ": "eq_eq_marker_%d.png", "DYNAMIC": "eq_dynamic_marker_%d.png", "STEREO": "eq_stereo_marker_%d.png", "OUTPUT": "eq_output_marker_%d.png"}
    left, right = (marker_files[tab] % 0, marker_files[tab] % 1) if tab in marker_files else ("eq_analyzer_left.png", "eq_analyzer_right.png")
    def local(rect):
        return [rect[0], rect[1] - 110, rect[2], rect[3]]
    def image(name, filename, rect, extra=None):
        data = {"version": 2, "imageType": "Regular", "colour": "0", "image": filename} if extra is None else extra   # v2: the shape every proven skin uses
        return {"version": 2, "componentData": {"version": 1, "name": name, "type": "Image", "data": data},
                "handle remapping": {"version": 1, "map": []},
                "bounds": {"version": 1, "acceptsHWFocus": "No", "showWhenDataModelInvalid": "Show", "whenVisible": "Always", "boundsType": "Absolute",
                           "bounds": "%d %d %d %d" % tuple(rect)}}
    instance = {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "eq_overlay_instance.png", "numFrames": 33, "handleName": host.p("overlay_instance")}
    parts = [image("Analyzer marker left", left, local(page["left"][0])), image("Analyzer marker right", right, local(page["right"][0]))]
    if tab == "EQ" and full:
        # Fullscreen graph: the eq-main markers are hidden and the eq-full markers shown while view_fullscreen is on, so the overlay swaps to its larger page.
        from PIL import Image
        kit.visible_when(parts, host.p("view_fullscreen"), 0, 2)
        shown = []
        for side, key in (("left", 0), ("right", 1)):
            rect, rgb = full[side]
            Image.new("RGBA", (6, 6), ((rgb >> 16) & 255, (rgb >> 8) & 255, rgb & 255, 255)).save(kit.stage / f"eq_full_marker_{key}.png")
            shown.append(image(f"Fullscreen marker {side}", f"eq_full_marker_{key}.png", local(rect)))
        parts += kit.visible_when(shown, host.p("view_fullscreen"), 1, 2)
    return parts + [image("Overlay Instance", None, local(page["instance"]), instance)]


def qlinks_for(host, tab):
    links = {f"Q-Link {n}": -1 for n in range(1, 17)}
    if tab == "EQ":
        for f in host.bands:
            if f["qlink"]:
                links[f"Q-Link {f['qlink']}"] = host.index[f"selected_{f['key']}"]
    elif tab != "ANALYZER":
        for f in host.pages:
            if f["tab"] == tab and f["qlink"]:
                ident = f"selected_dynamic_{f['key']}" if tab == "DYNAMIC" else f"{tab}_{f['key']}"
                links[f"Q-Link {f['qlink']}"] = host.index[ident]
    return links


def replacement_strings(host):
    out = {}
    types = [FILTER_NAMES[n] for n in binding_names(r"types")]
    placements = [PLACEMENT_NAMES[n] for n in binding_names(r"placements")]
    out[host.selected("filterType")] = types
    for band in range(1, CHIP_BANDS + 1):
        out[host.p(f"b{band}_filterType")] = types
    out[host.selected("placement")] = placements
    for ident, strings in host.choices.items():
        if ident != "view_list":   # the open flag has no entry: the host would quantise it to the steps of the entry (mpckit skin-host-behaviour.md)
            out[host.p(ident)] = strings
    out[host.p("limiter_mode")] = host.choices["limiter_mode"]
    return out


def build(mpckit, stage):
    host = Host()
    overlay = overlay_pages()
    kit = Kit(mpckit, stage)
    kit.choices = replacement_strings(host)
    kit.flag = host.p("view_list")
    files = {}
    tab_files = {}
    for number, tab in enumerate(TABS, 1):
        kit.tab_index = number - 1
        components = PAGES[tab](kit, host) + overlay_hooks(kit, host, tab, overlay[tab], overlay.get("EQ FULL")) + kit.list_panels()
        for entry in components:   # MpcKit panel titles are Text labels too: bind their Data handle like the kit labels above
            if entry["componentData"]["type"] == "Label" and entry["componentData"]["data"].get("type") == "Text" and not entry["handle remapping"]["map"]:
                entry["handle remapping"] = {"version": 1, "map": [{"key": "Data", "value": "Parameter 0"}]}
        fill = {"version": 1, "colour": kit.argb("surface.canvas"), "image": ""}
        tui = {"version": 1, "tabName": tab, "componentDefinition": {
            "version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": fill, "unfocussed": dict(fill)},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": components},
            "qlinkBoundsData": []}   # required key of a version 1 tab (SDK docs/ui-reference.md 3.5); a missing key fails the whole TUI.json
        tab_files[f"tab{number:02d}/screen01.json"] = {"tui": tui, "qlinks": {"Bank Direction": "Row", "Q-Links": qlinks_for(host, tab)}}
    replacements = [{"key": k, "value": v} for k, v in sorted(replacement_strings(host).items(), key=lambda kv: int(kv[0].split()[1]))]
    common = {"pageData": {"version": 1, "componentDefinitions": {"version": 2, "importFiles": [],
              "localComponentDefinitions": [{"key": k, "value": v} for k, v in sorted(kit.defs.items())]},
              "replacementStrings": [{"key": k, "value": v} for k, v in ((r["key"], r["value"]) for r in replacements)], "info": INFO}}
    files["layout.json"] = {"formatVersion": 1, "format": "modular"}
    files["tui-common.json"] = common
    program = qlinks_for(host, "EQ")
    files["qlinks-common.json"] = {"version": 4, "info": {"version": 1, "type": "CompleteDescription"}, "Screen Mode Q-Links": {"version": 4}, "Program Mode Q-Links": program}
    files.update(tab_files)
    files["@header"] = targets_header(kit)
    return files


def targets_header(kit):
    """ChoiceListTargets.h: the parameter index every in-page list edits, by list id - 1 (the control worker closes list k on a write to that parameter)."""
    indices = [int(handle.split()[1]) for _, handle in kit.lists]
    tabs = ",".join(str(tab) for tab, _ in kit.lists)
    body = ",".join(str(i) for i in indices)
    return ("#pragma once\n// Generated by tools/generate-eq-skin.py (do not edit): the host parameter of every dropdown list of the skin, list id k = entry k - 1.\n"
            "namespace synthyboy::mpc {\ninline constexpr int choiceListTargets[]={" + body + "};\n"
            "inline constexpr int choiceListTabs[]={" + tabs + "};\ninline constexpr int choiceListCount=" + str(len(indices)) + ";\n}\n")


def studio_colors_header(style):
    colors = [f"inline constexpr uint32_t {role} = 0x{style.color(token)[1:]}ffu;"
              for role, token in STUDIO_COLORS.items()]
    return "\n".join([
        "#pragma once",
        "// Generated by tools/generate-eq-skin.py from the pinned MpcKit Studio variant.",
        "#include <cstdint>",
        "namespace synthyboy::mpc::studio {",
        *colors,
        "inline constexpr uint32_t canvasRgb = canvas >> 8;",
        "inline constexpr uint32_t alpha(uint32_t color, unsigned value) { return (color & 0xffffff00u) | value; }",
        "}",
        "",
    ])


def dump(value):
    return json.dumps(value, indent=2) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--mpckit", required=True, type=Path, help="pinned MpcKit checkout (read only)")
    parser.add_argument("--out", type=Path, default=ROOT / "skin", help="skin source directory (default skin/)")
    parser.add_argument("--check", action="store_true", help="write nothing; print a diff and exit 1 if the output differs")
    args = parser.parse_args()
    out = args.out.resolve()
    # Exporting a preview must never update the source tree's host binding.
    preview = out != (ROOT / "skin").resolve()
    targets = out / TARGETS_H.name if preview else TARGETS_H
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / "resources"
        stage.mkdir()
        files = build(args.mpckit.resolve(), stage)
        header = files.pop("@header")
        if not preview:
            from components import style
            studio_header = studio_colors_header(style)
        generated = {name: dump(value) for name, value in files.items()}
        # The overlay detector requires the original marker colours and instance filmstrip.
        # Only the fullscreen pair is generated. A fresh export needs all the other assets too.
        hooks = {entry["componentData"]["data"]["image"]
                 for screen in files.values() if "tui" in screen
                 for entry in screen["tui"]["componentDefinition"]["componentsData"]
                 if HOOK_PICTURES.fullmatch(entry["componentData"]["data"].get("image", ""))}
        for name in hooks:
            source = ROOT / "skin/resources" / name
            if not source.is_file():
                raise FileNotFoundError(f"Missing overlay hook: {source}")
            if preview:
                shutil.copyfile(source, stage / name)
        pictures = {p.name: p.read_bytes() for p in stage.iterdir()}
        resources = out / "resources"
        old_pictures = {p.name for p in resources.iterdir() if not HOOK_PICTURES.fullmatch(p.name)} if resources.is_dir() else set()
        differences = []
        for name, text in generated.items():
            path = out / name
            old = path.read_text() if path.is_file() else ""
            if old != text:
                differences.append(name)
                if args.check:
                    sys.stdout.writelines(difflib.unified_diff(old.splitlines(True), text.splitlines(True), f"a/{name}", f"b/{name}", n=0))
        for name, data in pictures.items():
            if not (resources / name).is_file() or (resources / name).read_bytes() != data:
                differences.append(f"resources/{name}")
        stale = sorted(old_pictures - set(pictures))
        differences += [f"resources/{name} (stale)" for name in stale]
        if not targets.is_file() or targets.read_text() != header:
            differences.append(str(TARGETS_H.name))
        if not preview and (not STUDIO_COLORS_H.is_file() or STUDIO_COLORS_H.read_text() != studio_header):
            differences.append(STUDIO_COLORS_H.name)
        if args.check:
            print("\n".join(differences) if differences else "skin is up to date")
            return 1 if differences else 0
        targets.parent.mkdir(parents=True, exist_ok=True)
        targets.write_text(header)
        if not preview:
            STUDIO_COLORS_H.write_text(studio_header)
        for name, text in generated.items():
            (out / name).parent.mkdir(parents=True, exist_ok=True)
            (out / name).write_text(text)
        resources.mkdir(parents=True, exist_ok=True)
        for name in stale:
            (resources / name).unlink()
        for name in pictures:
            shutil.copyfile(stage / name, resources / name)
        print(f"wrote {len(generated)} files and {len(pictures)} pictures to {out}; removed {len(stale)} stale pictures")
    return 0


if __name__ == "__main__":
    sys.exit(main())
