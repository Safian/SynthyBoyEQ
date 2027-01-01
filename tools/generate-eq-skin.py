#!/usr/bin/env python3
"""Generate the SynthyBoyEQ MPC skin (skin/tab01..tab05, resources, Q-Links) from the pinned MpcKit native components.

usage: generate-eq-skin.py --mpckit MPCKIT_DIR [--out skin] [--check]

Every `Parameter N` handle is the HOST INDEX of a parameter id, read from platform/MPC/SDKAdapter/params.lock (line number = index,
the file the host-side C++ test keeps equal to HostParams.h). Choice strings are read from HostParams.h, overlay markers and instance
rectangles from MpcKitAnalyzer.h. Nothing is copied by hand. The Q-Link banks stand in QLINKS / QLINK_AREAS; QLinkTargets.h is written from them.
The graph / spectrum rectangles of the GPU overlay are left empty; the marker and instance pictures (overlay hooks) are never rewritten.
An alternate --out copies the overlay hooks and places the generated headers alongside the preview.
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
QLINK_TARGETS_H = ADAPTER / "include/SDKAdapter/QLinkTargets.h"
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
    "red": "#dc3c3c",   # a true red, as in later SynthyBoy palettes; accent.red of the pinned kit is an orange
    "lavender": "theme.neon.src.4",
    "pink": "theme.neon.src.5",
    "greenDark": "radio.active.bottom",
}
INFO = {"version": 1, "type": "CompleteDescription"}
TABS = ("EQ", "DYNAMIC", "ANALYZER", "STEREO", "OUTPUT")
# Pictures that the overlay detector reads; the generator never rewrites them (see test-generate-eq-skin.py).
HOOK_PICTURES = re.compile(r"eq_(eq|dynamic|stereo|output)_marker_[01]\.png|eq_analyzer_(left|right)\.png|eq_overlay_instance\.png")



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


def host_flags():
    """The ids of the on / off parameters."""
    ids = set(re.findall(r'\bflag\("(\w+)"', HOST_PARAMS_H.read_text())) | set(re.findall(r'^ADV_(?:PARAM|SLOT)\(Bool,\w+,"(\w+)"', ADVANCED_DEF.read_text(), re.M))
    return ids | {"selected_enabled", "STEREO_swap", "OUTPUT_bypass", "OUTPUT_polarity"}


def host_integers():
    """{id: number of values} of the whole-number parameters."""
    return {ident: int(high) - int(low) + 1 for ident, low, high in re.findall(r'\binteger\("(\w+)","[^"]*",(\d+),(\d+),', HOST_PARAMS_H.read_text())}


def band_fields():
    rows = []
    for line in BAND_DEF.read_text().splitlines():
        match = re.fullmatch(r'BAND_FIELD\((\w+),\s*(\d+),\s*(\w+),\s*"([^"]+)"\)', line.strip())
        if match:
            rows.append({"key": match.group(3), "label": match.group(4)})
    return rows


def page_fields():
    rows = []
    for line in PAGE_DEF.read_text().splitlines():
        match = re.fullmatch(r'PAGE_HOST_FIELD\((\w+),\s*"(\w+)",\s*"(\w+)",\s*"([^"]+)"\)', line.strip())
        if match:
            rows.append({"tab": match.group(1), "key": match.group(3), "label": match.group(4)})
    return rows


def binding_names(array):
    text = BAND_BINDING_H.read_text()
    block = re.search(array + r"\{(.*?)\};", text, re.S).group(1)
    return [item.strip().split("::")[-1].strip('"') for item in block.split(",") if item.strip()]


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
        self.names = list(self.index)
        self.choices = host_choices()
        self.flags = host_flags()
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


def _icon_fit(pen, x, y, s, colour, width):
    """Two edges and the arrows that bring what is between them into view."""
    for sign in (1, -1):
        edge, tip = y + s * (.5 - sign * .4), y + s * (.5 - sign * .1)
        pen.line(((x + s * .14, edge), (x + s * .86, edge)), fill=colour, width=width)
        pen.line(((x + s * .5, edge), (x + s * .5, tip)), fill=colour, width=width)
        pen.line(((x + s * .32, tip - sign * s * .17), (x + s * .5, tip), (x + s * .68, tip - sign * s * .17)), fill=colour, width=width, joint="curve")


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


def _icon_listen(pen, x, y, s, colour, width):
    """Headphones."""
    pen.arc((x + s * .14, y + s * .14, x + s * .86, y + s * .86), 180, 360, fill=colour, width=width)
    for left in (.10, .72):
        pen.rounded_rectangle((x + s * left, y + s * .5, x + s * (left + .18), y + s * .86), radius=s * .05, fill=colour)


def _icon_duplicate(pen, x, y, s, colour, width):
    pen.rounded_rectangle((x + s * .12, y + s * .3, x + s * .66, y + s * .88), radius=s * .07, outline=colour, width=width)
    pen.line(((x + s * .34, y + s * .3), (x + s * .34, y + s * .14), (x + s * .88, y + s * .14), (x + s * .88, y + s * .7), (x + s * .66, y + s * .7)), fill=colour, width=width, joint="curve")


def _icon_split(pen, x, y, s, colour, width):
    for k, (top, bottom) in zip((.3, .5, .7), ((.3, .7), (.18, .82), (.3, .7))):
        pen.line(((x + s * k, y + s * top), (x + s * k, y + s * bottom)), fill=colour, width=width + 1)


ICONS = {"undo": _icon_undo, "redo": _icon_redo, "swap": _icon_swap, "spectrum": _icon_spectrum, "keys": _icon_keys, "sketch": _icon_sketch,
         "zoom_in": _icon_zoom_in, "zoom_out": _icon_zoom_out, "fullscreen": _icon_fullscreen, "fit": _icon_fit, "dots": _icon_dots, "plus": _icon_plus, "layers": _icon_layers,
         "solo": _icon_solo, "listen": _icon_listen, "duplicate": _icon_duplicate, "split": _icon_split}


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
                "TiltShelf": lambda t: -.5 * _step(t, .5, .18),
                "FlatTilt": lambda t: .6 - 1.2 * t}


# ---------------------------------------------------------------- component construction
LIST_SLOTS, LIST_ROWS, LIST_PAGES = 24, 10, 4   # HostView.h listSlots, listRows, listPages
LIST_GATE = ["-", "List", "-"]   # three steps: the host closes a popup on a tap beside it only when its handle has replacementStrings (MpcKit choice_list.gate_strings)
LIST_TEXT = 29   # glyph size of a row, the 44 px font height of MpcKit


VALUE_EDITOR = "eq value editor"
OVERLAY_BASE = "version (overlay base)"   # an overlay widget has a second "version" key (SDK ui-reference 6.10); dump() writes it


def value_editor(polarity):
    """The MPC's full-screen value editor (SDK ui-reference 6.10 and 9.1). Focus Lost closes it."""
    clear = {"version": 1, "colour": "0", "image": ""}
    lost = {"version": 1, "onAction": "Focus Lost", "handler": "Focus Lost", "handleName": "Focus Lost", "additionalData": ""}
    data = {"version": 2, OVERLAY_BASE: 1, "actions": [lost], "overlayType": "Knob With Header", "scaleType": "Linear",
            "polarityType": polarity, "showMinusSign": True, "handleName": "Data"}
    return {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)}, "ignoreMousePresses": True,
            "disableCoarseDataWheel": False, "componentsData": [{
                "version": 2, "componentData": {"version": 1, "name": "overlay", "type": "KnobOverlay", "data": data}, "handle remapping": {"version": 1, "map": []},
                "bounds": {"version": 1, "acceptsHWFocus": "Yes", "showWhenDataModelInvalid": "Show", "whenVisible": "Always", "boundsType": "Absolute",
                           "bounds": "0 0 1280 800"}}]}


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
        self.rotary.write_pictures(stage)
        self.defs = {f"{VALUE_EDITOR}{suffix}": value_editor(polarity) for suffix, polarity in (("", "Unipolar"), (" bipolar", "Bipolar"))}
        self.choices = {}   # {skin handle: [row texts]} of every choice parameter (replacement_strings), set by build()
        self.lists = {}  # target handle -> one-based list number
        self.tab_index = None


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

    def dial_cell(self, d, width, polarity):
        """The dial with its focus ring. The cell is the focus stop and none of its parts is one (SDK ui-reference 5 and 9): then a touch moves the
        data wheel to this dial. A double tap or a push of the wheel opens the MPC's own value editor."""
        if width < d:
            raise ValueError(f"dial cell {width} px is narrower than dial {d} px")
        from components.style import focus_ring_data
        bipolar = polarity == "BiPolar"
        height, left = DIAL_HEIGHT, (width - d) // 2
        key = f"rotaryDial_{'bi' if bipolar else 'uni'}_{width}x{height}"
        if key not in self.defs:
            ring = self.entry("focus", "Focus", focus_ring_data(), (0, 0, width, height), hide=False)
            ring["bounds"]["whenVisible"] = "WhenFocussed"
            clear = {"version": 1, "colour": "0", "image": ""}
            self.defs[key] = {"version": 2, "actions": [{"version": 1, "onAction": trigger, "handler": "Show Overlay", "handleName": "Data",
                                                         "additionalData": VALUE_EDITOR + (" bipolar" if bipolar else "")} for trigger in ("Double Click", "Enter Pressed")],
                              "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)}, "ignoreMousePresses": False, "disableCoarseDataWheel": False,
                              "componentsData": [ring, self.entry("ring", "Image", self.rotary.ring_image_data(polarity), (left, 24, d, d), hide=False),
                                                 self.entry("knob", "Knob", self.rotary.knob_data(), (left, 24, d, d), hide=False)]}
        return key, height

    def dial(self, x, y, handle, caption, polarity="UniPolar", width=None):
        """caption above, native two-layer dial, display value below (all bound to the host parameter), centred in a cell of `width` from x. The dial cell covers
        both texts and comes last, because a Label over a cell takes its touch."""
        width = width or DIAL_CELL
        key, height = self.dial_cell(DIAL, width, polarity)
        return [self.label((x, y, width, CAPTION), caption.upper(), 14, "text.caption", "horizontallyCentred verticallyCentred"),
                self.value((x, y + height - 28, width, 28), handle, 20, "accent.cyan", name=caption + " value"),
                self.entry(caption + " dial", key, {"version": 1, "handleName": "Data"}, (x, y, width, height), [("Data", handle)], focus="Yes")]

    def field(self, x, y, width, caption, *controls):
        """The caption line above one row of controls."""
        return [self.label((x, y, width, CAPTION), caption.upper(), 14), *controls]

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
        elif self.fit_width(variant, text, rect[2], rect[3]) != rect[2]:
            raise ValueError(f"button text does not fit: {text!r} in {rect[2]} px")   # a wider face would eat the gap to its neighbour
        pictures = self.bt.action_pictures({"variant": variant, "text": text or icon, "icon": icon, "size": (rect[2], rect[3])})
        self.bt.write_pictures(self.stage, pictures)
        bound = f"ResetOnGestureEnd/{handle}" if momentary else handle
        item = self.bt.button(name or text or icon, rect, pictures["on"][0], pictures["off"][0], index, count)
        item["componentData"]["data"]["handleName"] = bound
        item["bounds"].update(acceptsHWFocus="No", showWhenDataModelInvalid="Hide")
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
                # Equal margins between the icon, the text and the right edge.
                pen.text((((slot + side) / 2 + w) / 2 * scale, h * scale / 2), text, font=font, fill=colour, anchor="mm")
            out[state] = face.resize((w, h), Image.Resampling.LANCZOS)
        stem = f"btn_drawn_{icon}_{re.sub('[^a-z0-9]+', '_', (text or '').lower()).strip('_')}_{w}x{h}"
        return {"on": (f"{stem}_on.png", out["on"]), "off": (f"{stem}_off.png", out["off"])}

    def drawn_button(self, rect, handle, icon, text=None, name=None, momentary=False, index=1, count=1):
        """A picture button whose face is an icon (and text): the icons MpcKit lacks are drawn by `ICONS`. The text must fit: width >= height + text width."""
        pictures = self.drawn_pictures(rect, icon, text)
        self.bt.write_pictures(self.stage, pictures)
        item = self.bt.button(name or text or icon, list(rect), pictures["on"][0], pictures["off"][0], index, count)
        item["componentData"]["data"]["handleName"] = f"ResetOnGestureEnd/{handle}" if momentary else handle
        item["bounds"].update(acceptsHWFocus="No", showWhenDataModelInvalid="Hide")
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
        item["bounds"].update(acceptsHWFocus="No", showWhenDataModelInvalid="Hide")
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


    def list_key(self, handle):
        # The opener names the popup of its own list.
        return f"list_{self.list_id(handle)}"

    def list_id(self, handle):
        if handle not in self.lists:
            if len(self.lists) >= LIST_SLOTS:
                raise ValueError("more lists than LIST_SLOTS")
            self.lists[handle] = len(self.lists) + 1
        return self.lists[handle]

    def finish_dropdown(self, definition, handle, w, h):
        """The opener of a list, as MpcKit's `nativeListTrigger`: a tap or a press of the wheel shows the host's popup and tells the plugin through the gate."""
        from components.native.button.button import TRANSPARENT_HIT, write_transparent_hit
        from components.style import focus_ring_data
        write_transparent_hit(self.stage)
        focus = self.entry("focus", "Focus", focus_ring_data(), (0, 0, w, h), hide=False)
        focus["bounds"]["whenVisible"] = "WhenFocussed"
        data = {"version": 2, "onImage": TRANSPARENT_HIT, "offImage": TRANSPARENT_HIT, "buttonId": len(LIST_GATE) - 1, "numButtonsInGroup": len(LIST_GATE),
                "handleName": "Open", "gestureBehaviour": "Instant"}
        definition["componentsData"].extend([focus, self.entry("open", "Button", data, (0, 0, w, h))])
        definition["actions"] = self.style.toggle_actions(handle="Open") + [
            {"version": 1, "onAction": trigger, "handler": "Show Overlay", "handleName": "Data", "additionalData": f"eq list {self.list_id(handle)}"}
            for trigger in self.style.CELL_TRIGGERS]
        return definition

    def studio_dropdown(self, w, h):
        # Studio uses the full cell face and its matching chevron. The 36 px
        # reference input uses the compact 32 px recipe at its existing size.
        size = f"selector.dropdown.size.{32 if h == 36 else h}"
        return self.selector.dropdown_definition(w, h, actions=[], skins_dir=self.stage, size=size)

    def dropdown_entry(self, name, key, handle, rect):
        """The focus stop of a list: Data = the choice, which the wheel steps, Open = the gate of the list (HostView.h)."""
        return self.entry(name, key, {"version": 1, "handleName": "Data"}, rect, [("Data", handle), ("Open", self.list_gate(self.list_id(handle)))], focus="Yes")

    def list_popups(self, host):
        """The popup of every list (SDK ui-reference 6.10, MpcKit choice_list.build_popup_definition and its sizes): the host's MenuOverlay bound to the gate
        of the list, the drawer, ten rows and the page buttons. The host draws the title (the name of the gate) and dims the page. It shows no names of a
        plugin's choices, so the names stand in the rows."""
        from components.native.choice_list import choice_list as kit
        kit.write_assets(self.stage)
        row = kit.build_row_definition()
        row["componentsData"] = [c for c in row["componentsData"] if c["componentData"]["name"] in ("Focus", "Tap")]
        self.defs[kit.keys()["row"]] = row
        self.defs[kit.keys()["prev"]], self.defs[kit.keys()["next"]] = kit.build_pager_definition(prev=True), kit.build_pager_definition(prev=False)
        size = self.style.size
        left, _, width, _ = drawer = size("choice_list.drawer")
        row_y, row_h, pager_y, pager_w = (size(f"choice_list.{key}") for key in ("row_y", "row_height", "pager_y", "pager_width"))
        text_x, _, text_w, _ = size("choice_list.value_rect")
        arrow_x, _, arrow_w, _ = size("choice_list.row_arrow_rect")
        if size("choice_list.rows") != LIST_ROWS:
            raise ValueError("MpcKit changed the rows of a list")
        page = host.p("view_list_page")
        for handle, k in self.lists.items():
            texts, gate, tick = self.choices[handle], self.list_gate(k), 28
            count, pages = len(texts), -(-len(texts) // LIST_ROWS)
            if not 2 <= count <= LIST_ROWS * LIST_PAGES:
                raise ValueError(f"list {k} has {count} rows")
            em = LIST_TEXT
            while max(self.bt.regular(em).getlength(text) for text in texts) > text_w - 10:   # the host's label has a border of 5 px
                em -= 1
            parts = [self.entry("overlay", "MenuOverlay", {"version": 1, OVERLAY_BASE: 1, "actions": self.style.focus_lost_actions(), "withNumbers": False, "handleName": "Data"},
                                (0, 0, 1280, 800), [("Data", gate)], focus="Yes", hide=False),
                     self.entry("panel", "Image", {"version": 2, "imageType": "Regular", "colour": self.argb("choice_list.panel"), "image": ""}, drawer, hide=False)]
            for i, text in enumerate(texts):
                y = row_y + i % LIST_ROWS * row_h
                name = self.label((left + text_x, y, text_w, row_h), text, em, "text.value", name=f"row {i + 1} text")
                mark = self.picture_entry(f"row {i + 1} current", self.tick_picture(tick), (left + arrow_x + (arrow_w - tick) // 2, y + (row_h - tick) // 2, tick, tick))
                key = self.entry(f"row {i + 1}", kit.keys()["row"], {"version": 1, "handleName": "Data"}, (left, y, width, row_h),
                                 [("Data", f"FromGesture/{host.p(f'view_list_row_{i % LIST_ROWS + 1}')}")], focus="Yes")
                self.visible_when([mark], handle, i, count)
                parts += [name, mark, key] if pages == 1 else self.visible_when([name, mark, key], page, i // LIST_ROWS, LIST_PAGES)
            if pages > 1:
                for i, (name, first, last) in enumerate((("prev", 1, pages - 1), ("next", 0, pages - 2))):
                    parts += self.visible_when([self.entry(name, kit.keys()[name], {"version": 1, "handleName": "Data"}, (left + i * pager_w, pager_y, pager_w, row_h),
                                                           [("Data", f"FromGesture/{host.p(f'view_list_{name}')}")], focus="Yes")], page, first, LIST_PAGES, last)
            clear = {"version": 1, "colour": "0", "image": ""}
            self.defs[f"eq list {k}"] = {"version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)},
                                         "ignoreMousePresses": True, "disableCoarseDataWheel": False, "componentsData": parts}

    def tick_picture(self, side, scale=4):
        """The mark of the current choice in a list."""
        from PIL import Image, ImageDraw
        filename = f"eq_list_tick_{side}.png"
        if not (self.stage / filename).is_file():
            face = Image.new("RGBA", (side * scale, side * scale))
            points = [(side * scale * x, side * scale * y) for x, y in ((.14, .54), (.40, .80), (.88, .22))]
            ImageDraw.Draw(face).line(points, fill=self.bt._style_color("accent.cyan"), width=3 * scale, joint="curve")
            face.resize((side, side), Image.Resampling.LANCZOS).save(self.stage / filename)
        return filename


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
            _, top, _, bottom = frame.getchannel("A").getbbox()   # every curve stands on the middle of the text beside it
            centred = Image.new("RGBA", frame.size)
            centred.paste(frame, (0, (side * scale - top - bottom) // 2))
            strip.paste(centred.resize((side, side), Image.Resampling.LANCZOS), (0, i * side))
        strip.save(self.stage / "eq_filter_icons.png")
        icon = self.entry("filter type icon", "Image", {"version": 2, "imageType": "FilmStrip", "colour": "0", "image": "eq_filter_icons.png", "numFrames": len(types),
                                                        "handleName": handle}, (rect[0] + 12, rect[1] + (h - side) // 2 + 1, side, side), hide=False)   # capitals stand 1 px below the middle of their line
        return [self.dropdown_entry(name, key, handle, rect), icon]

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
        return self.dropdown_entry(name, key, handle, rect)

    def segments(self, x, width, texts):
        """[(x, width)] of the segments that fill `width`: equal ones when every text fits, else each as wide as its text needs plus an equal share of the rest."""
        room = width - SEGMENT * (len(texts) - 1)
        needed = [self.fit_width("header_toggle", text, CONTROL, CONTROL) for text in texts]
        if sum(needed) > room:
            raise ValueError(f"{texts} need {sum(needed)} px, got {room}")
        if max(needed) * len(texts) <= room:
            needed = [0] * len(texts)
        rest, out = room - sum(needed), []
        for i, need in enumerate(needed):
            w = need + rest * (i + 1) // len(texts) - rest * i // len(texts)
            out.append((x, w))
            x += w + SEGMENT
        return out

    def radio(self, x, y, width, texts, handle):
        """One choice as a row of segments, with the face of the other buttons: the kit's radio face is only 32 px high."""
        return [self.picture_button((sx, y, w, CONTROL), handle, t, index=i, count=len(texts), name=f"{t} {i}")
                for i, (t, (sx, w)) in enumerate(zip(texts, self.segments(x, width, texts)))]

    def toggles(self, x, y, width, items):
        """Independent on / off buttons [(text, handle, name)] that fill `width`."""
        w = (width - PAIR * (len(items) - 1)) // len(items)
        return [self.picture_button((x + i * (w + PAIR), y, w, CONTROL), handle, text, name=name) for i, (text, handle, name) in enumerate(items)]

    def stop(self, name, key, buttons, touch=True):
        """One stop of the hardware cursor: a button, or the segments of one choice. The faces stand below the focus ring and a transparent copy of every
        button above it, because the ring takes the touches while it shows. The wheel steps the value and its press toggles a single button. A momentary
        button acts on the press only: its Data is FromGesture, which the wheel does not write. touch=False leaves the touch buttons to the page."""
        from components.style import focus_ring_data
        from components.native.button.button import TRANSPARENT_HIT, write_transparent_hit
        write_transparent_hit(self.stage)
        rects = [tuple(map(int, b["bounds"]["bounds"].split())) for b in buttons]
        left, top = min(q[0] for q in rects), min(q[1] for q in rects)
        width, height = max(q[0] + q[2] for q in rects) - left, max(q[1] + q[3] for q in rects) - top
        [handle] = {b["componentData"]["data"]["handleName"] for b in buttons}
        momentary = handle.startswith("ResetOnGestureEnd/")
        single = buttons[0]["componentData"]["data"]["numButtonsInGroup"] == 1
        gates = [b["bounds"].get("additionalInvalidatingHandles", []) for b in buttons]
        common = [gate for gate in gates[0] if all(gate in other for other in gates)]
        ring = self.entry("focus", "Focus", focus_ring_data(), (0, 0, width, height), hide=False)
        ring["bounds"]["whenVisible"] = "WhenFocussed"
        faces, hits = [], []
        for button, q, own in zip(buttons, rects, gates):
            face = copy.deepcopy(button)
            face["componentData"]["data"]["handleName"] = "Touch" if momentary else "Data"
            if single:   # one definition serves every button of the same look
                face["componentData"]["name"] = "face"
            face["bounds"]["bounds"] = f"{q[0] - left} {q[1] - top} {q[2]} {q[3]}"
            face["bounds"].pop("additionalInvalidatingHandles", None)
            face["bounds"]["version"] = 1
            if rest := [gate for gate in own if gate not in common]:
                face["bounds"].update(version=2, additionalInvalidatingHandles=rest)
            hit = copy.deepcopy(face)
            hit["componentData"]["name"] += " touch"
            hit["componentData"]["data"].update(onImage=TRANSPARENT_HIT, offImage=TRANSPARENT_HIT)
            faces.append(face)
            hits.append(hit)
        press = {"version": 1, "onAction": "Enter Pressed", "handler": "Toggle Switch", "handleName": "Press" if momentary else "Data", "additionalData": ""}
        clear = {"version": 1, "colour": "0", "image": ""}
        definition = {"version": 2, "actions": [press] if single else [], "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)},
                      "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": [*faces, ring, *(hits if touch else [])]}
        if self.defs.setdefault(key, definition) != definition:
            key += f"_{TABS[self.tab_index].lower()}"
            if self.defs.setdefault(key, definition) != definition:
                raise ValueError(f"two focus stops named {key}")
        target = handle.rpartition("/")[2]
        mapping = [("Data", f"FromGesture/{target}"), ("Touch", handle), ("Press", target)] if momentary else [("Data", handle)]
        entry = self.entry(name, key, {"version": 1, "handleName": "Data"}, (left, top, width, height), mapping, focus="Yes")
        if common:
            entry["bounds"].update(version=2, additionalInvalidatingHandles=list(common))
        return entry

    def focus_stops(self, host, components):
        """Turns every button of a page into a stop of the hardware cursor; the segments of one choice are one stop. The host walks the stops row by row."""
        from components.native.button.button import TRANSPARENT_HIT
        groups = {}
        for i, c in enumerate(components):
            data = c["componentData"]["data"]
            if c["componentData"]["type"] == "Button":
                groups.setdefault(data["handleName"] if data["numButtonsInGroup"] > 1 else i, []).append(c)
        out, last = [], {id(members[-1]): (group, members) for group, members in groups.items()}
        for c in components:
            if c["componentData"]["type"] != "Button":
                out.append(c)
                continue
            if id(c) not in last:
                continue
            group, members = last[id(c)]
            data = c["componentData"]["data"]
            target = data["handleName"].rpartition("/")[2]
            ident = host.names[int(target.split()[1])]
            if data["handleName"].startswith("ResetOnGestureEnd/"):
                kind = "press"
            else:
                kind = "toggle"
                if target not in self.choices:   # one click of the data wheel is one step
                    if ident not in host.flags:
                        raise ValueError(f"no choices for {ident}")
                    self.choices[target] = ["Off", "On"]
            if ident == "selected_band":
                # A touch on another band leaves the wheel on the dial it turns, so its buttons stand on the page and not in the stop.
                out.append(self.stop(ident, f"focusGroup_{ident}", members, touch=False))
                for button in members:
                    button["componentData"]["name"] += " touch"
                    button["componentData"]["data"].update(onImage=TRANSPARENT_HIT, offImage=TRANSPARENT_HIT)
                out += members
            elif group.__class__ is str:
                out.append(self.stop(ident, f"focusGroup_{ident}", members))
            else:
                out.append(self.stop(c["componentData"]["name"], f"focusButton_{data['onImage'].rpartition('.')[0]}_{kind}", members))
        return [self.row_stop(c) for c in out]

    def row_stop(self, entry):
        """The host sorts the stops by their tops, and tops up to about 40 px apart are one row to it. The upper field row (490) stands between the first two
        rows of the panel's buttons (468 and 516), so its stops start at the caption: the rows of a panel are then 468, 516 and 564."""
        x, y, w, h = map(int, entry["bounds"]["bounds"].split())
        if entry["bounds"]["acceptsHWFocus"] != "Yes" or y != ROWS[0] + CAPTION:
            return entry
        key = entry["componentData"]["type"]
        definition = copy.deepcopy(self.defs[key])
        for child in definition["componentsData"]:
            cx, cy, cw, ch = child["bounds"]["bounds"].split()
            child["bounds"]["bounds"] = f"{cx} {int(cy) + CAPTION} {cw} {ch}"
        self.defs[key + CAPTIONED] = definition
        entry["componentData"]["type"] = key + CAPTIONED
        entry["bounds"]["bounds"] = f"{x} {y - CAPTION} {w} {h + CAPTION}"
        return entry

    def q_banks(self, host, tab, components):
        """A touch on a control chooses the bank in whose area it stands (`Q-Link` action, SDK ui-reference 4.2). The action needs a handle of its own, because
        the control's parameter is not the knob's."""
        action = {"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": "QBank", "additionalData": ""}
        for c in components:
            if c["bounds"]["acceptsHWFocus"] != "Yes":
                continue
            x, y, w, h = map(int, c["bounds"]["bounds"].split())
            bank = next((i for i, (ax, ay, aw, ah) in enumerate(QLINK_AREAS[tab]) if ax <= x + w / 2 < ax + aw and ay <= y + h / 2 < ay + ah), None)
            actions = self.defs[c["componentData"]["type"]]["actions"]
            if action not in actions:
                actions.append(action)
            # outside the areas: a parameter that no knob holds
            c["handle remapping"]["map"].append({"key": "QBank", "value": host.p("overlay_instance" if bank is None else f"q_{tab.lower()}_{4 * bank + 1}")})
        return components

    def frame_off(self, name, gate):
        """While this shows, the host draws no frame around the active bank (SDK ui-reference 4.1, component version 4). The host asks only components
        that can hold the focus; "Children" is enough."""
        clear = {"version": 1, "colour": "0", "image": ""}
        self.defs["qLinkFrameOff"] = {"version": 4, "actions": [], "backgroundData": {"version": 1, "focussed": clear, "unfocussed": dict(clear)}, "ignoreMousePresses": True,
                                      "disableCoarseDataWheel": False, "hideQLinkBounds": True, "componentsData": []}
        handle = gate.rpartition("/")[2]
        entry = self.entry(name, "qLinkFrameOff", {"version": 1, "handleName": "Data"}, (0, 0, 1, 1), [("Data", handle)], focus="Children")
        entry["bounds"].update(version=2, additionalInvalidatingHandles=[gate])
        return entry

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
        return self.dropdown_entry(name, key, handle, rect)


# ---------------------------------------------------------------- page layout
# One spacing scale for the five tabs (platform/MPC/UI/DesignSystem/design.md). Every tab has the same three blocks: the toolbar, the overlay graph and the
# control panel. EQ and DYNAMIC have the band chips between the graph and the panel. The test test_one_spacing_scale checks the distances.
EDGE = 12      # page edge to block, block to block, panel edge to control, field to field
GROUP = 24     # between two groups of controls inside a panel
PAIR = 8       # between buttons that belong together
SEGMENT = 4    # between the segments of one choice
CONTROL = 40   # height of every button, list and segment
CAPTION = 22   # caption line above a control
CAPTIONED = "_captioned"   # suffix of a stop that reaches up over its caption (Kit.row_stop)
DIAL, DIAL_HEIGHT, DIAL_CELL = 80, 136, 92
FIELD = CAPTION + CONTROL
WIDTH, HEIGHT = 1280, 628
RIGHT = WIDTH - EDGE
TOP = EDGE
PANEL_HEIGHT = 2 * EDGE + DIAL_HEIGHT
PANEL_Y = HEIGHT - EDGE - PANEL_HEIGHT
CHIPS_Y = PANEL_Y - EDGE - CONTROL
ROW = PANEL_Y + EDGE                                      # top of the panel's content
ROWS = (ROW, ROW + FIELD + EDGE)                          # two captioned fields are as high as a dial
ICON_ROWS = tuple(ROW + i * (CONTROL + PAIR) for i in range(3))   # and so are three buttons
STATUS_X = 1150
DIALS_X = 2 * EDGE + CONTROL + EDGE   # the first dial cell right of the panel's button column

# Every panel reads from the left: buttons, dials, lists and choices. The Q-Link banks follow it: bank 1 = the first four dials, then the further dials and
# the lists and choices column by column; the last bank stands in the row above the graph or the panel. The places that are left take the on / off switches
# and view choices of the same page (QLINK_GUESTS), so no knob is empty while the page shows something it could turn. Actions have no knob.
# {tab: {knob: possible targets}}; a target is an id, or (id or None, gate id, first step, last step). The first one whose gate is met counts.
CUTS, TILT = (3, 4), (9, 9)   # steps of selected_filterType, checked in check_qlinks
QLINKS = {
    "EQ": {1: ["selected_band"], 2: ["selected_frequencyHz"], 3: ["selected_gainDb"], 4: [("selected_flatTiltSlope", "selected_filterType", *TILT), "selected_q"],
           5: ["selected_filterType"], 6: [("selected_cutSlopeFine", "selected_filterType", 0, 4), ("selected_cutSlopeFine", "selected_filterType", 6, 6), ("selected_cutSlopeFine", "selected_filterType", 8, 8), "view_multi"], 7: ["selected_placement"], 8: ["split_mode"],
           9: ["phase_mode"], 10: ["phase_quality"], 11: ["selected_enabled"], 12: [("selected_cutMode", "selected_filterType", *CUTS), "selected_solo"],
           13: [("view_scale_root", "view_toolbar", 1, 1), "view_range"], 14: [("view_scale", "view_toolbar", 1, 1), "view_zoom"],
           15: [("view_piano", "view_toolbar", 1, 1), ("view_pan", "view_zoom", 1, 6), "view_spectrum"], 16: ["view_keys"]},
    "DYNAMIC": {**{knob: [(f"spectral_{spectral}", "view_dynamic", 1, 1), f"selected_dynamic_{dynamic}"] for knob, spectral, dynamic in (
                    (1, "thresholdDb", "thresholdDb"), (2, "rangeDb", "rangeDb"), (3, "density", "ratio"), (4, "tilt", "kneeDb"), (5, "attackMs", "attackMs"),
                    (6, "releaseMs", "releaseMs"), (9, "autoTiming", "mode"), (10, "fft", "detector"))},
                7: [("spectral_lowHz", "view_dynamic", 1, 1), "selected_dynamic_hpf"], 8: [("spectral_highHz", "view_dynamic", 1, 1), "selected_dynamic_lpf"], 11: [("spectral_autoThreshold", "view_dynamic", 1, 1), "selected_dynamic_trigger"],
                12: [("spectral_autoRange", "view_dynamic", 1, 1), "selected_dynamic_stereoLink"], 13: ["selected_band"],
                14: [("spectral_enabled", "view_dynamic", 1, 1), "selected_dynamic_enabled"], 15: [("spectral_stereoLink", "view_dynamic", 1, 1), "selected_dynamic_autoThreshold"],
                16: [("spectral_delta", "view_dynamic", 1, 1), "selected_dynamic_autoTiming"]},
    "ANALYZER": {4: ["match_capture_source"], 9: ["match_bands"], 10: ["match_smoothing"], 11: ["match_amount"], 12: ["match_reference_input"], 13: ["analyzer_mode"],
                 14: ["analyzer_freeze"], 15: [("analyzer_hold", "analyzer_mode", 0, 0), "OUTPUT_bypass"], 16: ["match_capture_reference"]},   # the rest: ANALYZER_CONTROLS
    "STEREO": {1: [("STEREO_width", "view_stereo", 0, 0), "selected_band"], 2: [("STEREO_balance", "view_stereo", 0, 0), "selected_frequencyHz"],
               3: [("STEREO_midGainDb", "view_stereo", 0, 0), "selected_gainDb"],
               4: [("STEREO_sideGainDb", "view_stereo", 0, 0), ("selected_flatTiltSlope", "selected_filterType", *TILT), "selected_q"],
               5: [("stereo_mono", "view_stereo", 0, 0), "selected_placement"], 6: [("stereo_monitor", "view_stereo", 0, 0), "split_mode"],
               7: [("STEREO_swap", "view_stereo", 0, 0), "stereo_link"], 8: [("selected_enabled", "view_stereo", 1, 1)],
               9: ["view_stereo"], 10: ["OUTPUT_bypass"], 11: [("selected_solo", "view_stereo", 1, 1)]},
    "OUTPUT": {1: [("phase_mode", "view_output", 1, 1), "OUTPUT_inputGainDb"], 2: [("phase_quality", "view_output", 1, 1), "OUTPUT_outputGainDb"],
               3: [("out_character", "view_output", 1, 1), "out_gainScale"], 4: [("out_oversampling", "view_output", 1, 1), "out_autoGainMode"],
               **{knob: [(f"limiter_{key}", "view_output", 0, 0)] for knob, key in ((5, "thresholdDb"), (6, "ceilingDb"), (7, "releaseMs"), (8, "lookaheadMs"), (10, "channelLink"))},
               9: [("out_dither", "view_output", 1, 1), "limiter_mode"], 11: [("limiter_enabled", "view_output", 0, 0)], 12: [("out_autoGain", "view_output", 0, 0)],
               13: ["view_output"], 14: ["out_delta"], 15: [("OUTPUT_polarity", "view_output", 0, 0)], 16: ["OUTPUT_bypass"]},
}
# These may stand outside the area of their bank: they fill places that are left.
QLINK_GUESTS = {"selected_enabled", "selected_solo", "selected_cutMode", "selected_band", "selected_dynamic_enabled", "selected_dynamic_autoThreshold",
                "selected_dynamic_autoTiming", "spectral_enabled", "spectral_stereoLink", "spectral_delta", "view_multi", "view_pan", "view_spectrum", "view_keys",
                "view_piano", "match_capture_source", "match_capture_reference", "match_reference_input", "OUTPUT_bypass", "OUTPUT_polarity", "out_autoGain", "limiter_enabled"}
# The areas of banks 1 - 4 (tab coordinates). The host frames the active one on MPC Key 61 and draws a small Q mark in its top left corner (Q_MARK px square),
# so an area starts in the gap left of its first control, and in the panel above the captions.
Q_MARK = 38
# They end with the panel: the graph that fills the page covers them (the host looks at hideQLinkBounds only when the focus moves).
BANK_Y, BANK_HEIGHT = PANEL_Y - 8, PANEL_HEIGHT + 8
QLINK_AREAS = {
    "EQ": [(66, BANK_Y, 394, BANK_HEIGHT), (460, BANK_Y, 464, BANK_HEIGHT), (924, BANK_Y, 230, BANK_HEIGHT), (588, TOP - 4, 452, CONTROL + 8)],
    "DYNAMIC": [(64, BANK_Y, 370, BANK_HEIGHT), (434, BANK_Y, 366, BANK_HEIGHT), (800, BANK_Y, 466, BANK_HEIGHT), (390, TOP - 4, 386, CONTROL + 8)],
    "ANALYZER": [(0, BANK_Y, 300, BANK_HEIGHT), (300, BANK_Y, 378, BANK_HEIGHT), (964, BANK_Y, 298, BANK_HEIGHT), (52, TOP - 4, 1090, CONTROL + 8)],
    "STEREO": [(66, BANK_Y, 558, BANK_HEIGHT), (624, BANK_Y, 650, BANK_HEIGHT), (52, TOP - 4, 266, CONTROL + 8)],
    "OUTPUT": [(0, BANK_Y, 610, BANK_HEIGHT), (870, BANK_Y, 392, BANK_HEIGHT), (610, BANK_Y, 260, BANK_HEIGHT), (52, TOP - 4, 386, CONTROL + 8)],
}
# Program mode shows no page of the plug-in: the sixteen knobs hold the parameters themselves.
PROGRAM_QLINKS = ("selected_band", "selected_frequencyHz", "selected_gainDb", "selected_q",
                  "selected_dynamic_thresholdDb", "selected_dynamic_rangeDb", "selected_dynamic_attackMs", "selected_dynamic_releaseMs",
                  "STEREO_width", "STEREO_balance", "STEREO_midGainDb", "STEREO_sideGainDb",
                  "OUTPUT_inputGainDb", "OUTPUT_outputGainDb", "limiter_thresholdDb", "limiter_ceilingDb")

CHIPS_PER_PAGE = 18   # HostView.h chipsPerPage; chipBands is 24
CHIP_BANDS = 24
CHIP_WIDTH, CHIP_HEIGHT, CHIP_GAP = 42, 36, 30
CHIP_X0, CHIP_PITCH = EDGE + CONTROL + PAIR, CHIP_WIDTH + SEGMENT


def panel(kit, x, width):
    return kit.panel_parts((x, PANEL_Y, width, PANEL_HEIGHT))


def dial_row(kit, x, specs, cell=DIAL_CELL):
    """[(caption, handle, polarity)] side by side from x."""
    return [part for i, (caption, handle, polarity) in enumerate(specs) for part in kit.dial(x + i * cell, ROW, handle, caption, polarity, cell)]


def toolbar(kit, host):
    """The parts at the same place on every tab: the plug-in's power button at the left, the state of the stopped-only settings and the reported delay at the
    right. The state and the delay are readouts, not controls."""
    width = RIGHT - STATUS_X
    return [kit.picture_button((EDGE, TOP, CONTROL, CONTROL), f"Invert/{host.page('OUTPUT', 'bypass')}", icon="power", name="power"),
            kit.value((STATUS_X, TOP, width, 20), host.p("adv_state"), 15, "accent.cyan", "right verticallyCentred", "settings state"),
            kit.value((STATUS_X, TOP + 20, width - 42, 20), host.p("adv_latency_ms"), 13, "text.caption", "right verticallyCentred", "latency ms"),
            kit.label((RIGHT - 38, TOP + 20, 38, 20), "delay", 13, "text.caption", "right verticallyCentred")]


def band_buttons(kit, host):
    """The selected band's buttons, the same three on EQ and in the per-band view of STEREO."""
    x = 2 * EDGE
    return [kit.picture_button((x, ICON_ROWS[0], CONTROL, CONTROL), host.selected("enabled"), icon="power", name="band power"),
            kit.drawn_button((x, ICON_ROWS[1], CONTROL, CONTROL), host.p("selected_solo"), "solo", name="solo"),
            kit.drawn_button((x, ICON_ROWS[2], CONTROL, CONTROL), host.p("act_band_duplicate"), "duplicate", name="duplicate", momentary=True)]


def chip_slots(page):
    """[(band index, slot position, gap before)] of a chip page, the rule of HostView.h chipShown: page 0 = bands 1 - 18 then 24, page 1 = band 1 then 7 - 24; the gap holds the "..." caption."""
    bands = list(range(CHIPS_PER_PAGE)) + [CHIP_BANDS - 1] if page == 0 else [0] + list(range(CHIP_BANDS - CHIPS_PER_PAGE, CHIP_BANDS))
    gap_after = CHIPS_PER_PAGE if page == 0 else 1   # number of chips before the "..." gap
    return [(band, pos, CHIP_GAP if pos == gap_after else 0) for pos, band in enumerate(bands)]


def chips_row(kit, host):
    """The band chip row of the design: [<] 18 numbered chips, "...", the end chip, [>], Add and Delete. Two pages (host parameter chip_page, shown by IndexedEnabling; page 0:
    bands 1 - 18 and 24, page 1: band 1 and 7 - 24; the arrows are momentary act_chip_prev / act_chip_next and the plugin moves the page with the selected band). Every chip is a
    radio step over selected_band with a 2-frame colour bar under it that follows the band's enabled parameter; the bar colour is the row of BandPalette.def (the overlay's colour)."""
    from PIL import Image
    y = CHIPS_Y
    parts = [kit.picture_button((EDGE, y, CONTROL, CONTROL), host.p("act_chip_prev"), icon="move_left", name="bands previous", momentary=True)]
    pages = [[], []]
    end = 0
    for page in range(2):
        shift = 0
        for band, pos, gap in chip_slots(page):
            shift += gap
            x = CHIP_X0 + pos * CHIP_PITCH + shift
            end = max(end, x + CHIP_WIDTH)
            if gap:   # the dots sit in the middle between the two chips
                pages[page].append(kit.label((x - gap - SEGMENT, y, gap + SEGMENT, CHIP_HEIGHT), "...", 16, "text.caption", "horizontallyCentred verticallyCentred", name="more bands"))
            # First and last stay at the same position on both pages.
            shared = band in (0, CHIP_BANDS - 1)
            if shared and page:
                continue
            row = parts if shared else pages[page]
            row.append(kit.picture_button((x, y, CHIP_WIDTH, CHIP_HEIGHT), host.selected("band"), str(band + 1), variant="radio", index=band, count=CHIP_BANDS, name=f"band {band + 1}"))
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
                                  "handleName": host.p(f"b{band + 1}_enabled")}, (x, y + CHIP_HEIGHT, CHIP_WIDTH, CONTROL - CHIP_HEIGHT), hide=True))
    for page in range(2):
        parts += kit.visible_when(pages[page], host.p("chip_page"), page, 2)
    add = end + PAIR + CONTROL + GROUP
    width = (RIGHT - add - PAIR) // 2
    parts += [kit.picture_button((end + PAIR, y, CONTROL, CONTROL), host.p("act_chip_next"), icon="move_right", name="bands next", momentary=True),
              kit.drawn_button((add, y, width, CONTROL), host.p("act_band_add"), "plus", "Add", name="add band", momentary=True),
              kit.drawn_button((RIGHT - width, y, width, CONTROL), host.p("act_band_delete"), "trash", "Delete", name="delete band", momentary=True)]
    return parts


def band_dials(kit, host, x, cell):
    """The selected band's four dials, the same bank on EQ and in the per-band view of STEREO. Q makes room for the slope of a Flat Tilt."""
    types = binding_names(r"types")
    tilt = types.index("FlatTilt")
    parts = dial_row(kit, x, (("Band", host.selected("band"), "UniPolar"), ("Freq", host.selected("frequencyHz"), "UniPolar"), ("Gain", host.selected("gainDb"), "BiPolar")), cell)
    parts += kit.visible_when(kit.dial(x + 3 * cell, ROW, host.selected("q"), "Q", "UniPolar", cell), host.selected("filterType"), 0, len(types), tilt - 1)
    return parts + kit.visible_when(kit.dial(x + 3 * cell, ROW, host.selected("flatTiltSlope"), "Tilt Slope", "BiPolar", cell), host.selected("filterType"), tilt, len(types))


def band_readout(kit, host, x):
    """The selected band in the toolbar of a page that has no EQ panel."""
    return [kit.label((x, TOP, 48, CONTROL), "BAND", 14, "text.caption"),
            kit.value((x + 48, TOP, 40, CONTROL), host.selected("band"), 26, "accent.cyan", name="selected band"),
            kit.value((x + 100, TOP, 120, CONTROL), host.selected("frequencyHz"), 20, "text.value", name="selected frequency"),
            kit.value((x + 232, TOP, 120, CONTROL), host.selected("filterType"), 20, "text.caption", name="selected filter")]


def view_switch(kit, host, width, ident, x=2 * EDGE + CONTROL):
    """Two views of one page, beside the power button (x=90: a Q-Link bank starts there): a radio over the view parameter (HostView.h PageView; the Q-Links follow it) and `shown(i, parts)`
    for the parts of view i."""
    texts, handle = host.choices[ident], host.p(ident)
    return kit.radio(x, TOP, width, texts, handle), (lambda i, parts: kit.visible_when(parts, handle, i, len(texts)))


def phase_fields(kit, host, x, width):
    """Phase mode over its quality, the same two lists on EQ and OUTPUT (stopped-only: the parameter is the request, the toolbar shows whether it is applied)."""
    return (kit.field(x, ROWS[0], width, "Phase", kit.dropdown((x, ROWS[0] + CAPTION, width, CONTROL), host.p("phase_mode"), "phase mode")) +
            kit.field(x, ROWS[1], width, "Linear quality", kit.dropdown((x, ROWS[1] + CAPTION, width, CONTROL), host.p("phase_quality"), "phase quality")))


def page_eq(kit, host):
    c = toolbar(kit, host)
    # Joined frames for undo / redo, A B + swap, spectrum / keyboard and zoom out / in (one shaded frame picture under flat buttons). Actions are momentary (the
    # plugin clears the flag); the view toggles are host parameters the plugin publishes to the overlay (HostView.h).
    frame, (undo, redo) = kit.joined(64, TOP, 104, CONTROL, 2, "undo redo frame")
    c += [frame, kit.flat_button(undo, host.p("act_undo"), "undo", name="undo", momentary=True), kit.flat_button(redo, host.p("act_redo"), "redo", name="redo", momentary=True)]
    frame, (slot_a, slot_b, swap) = kit.joined(180, TOP, 156, CONTROL, 3, "ab frame")
    c += [frame] + [kit.flat_button(rect, host.p("ab_slot"), text=label, name=f"slot {label}", index=i, count=2) for i, (rect, label) in enumerate(zip((slot_a, slot_b), host.choices["ab_slot"]))]
    c += [kit.flat_button(swap, host.p("act_ab_copy"), "swap", name="copy ab", momentary=True)]
    frame, (spectrum, keys) = kit.joined(348, TOP, 104, CONTROL, 2, "spectrum keys frame")
    c += [frame, kit.flat_button(spectrum, host.p("view_spectrum"), "spectrum", name="spectrum"), kit.flat_button(keys, host.p("view_keys"), "keys", name="keyboard")]
    c += [kit.drawn_button((464, TOP, 124, CONTROL), host.p("view_sketch"), "sketch", "EQ Sketch", name="eq sketch")]
    # The dots button swaps the graph view controls beside it, x 626 to 1086, for the note grid.
    more = host.p("view_toolbar")
    frame, (zoom_out, zoom_in) = kit.joined(626, TOP, 104, CONTROL, 2, "zoom frame")
    c += kit.visible_when([frame, kit.flat_button(zoom_out, host.p("act_zoom_out"), "zoom_out", name="zoom out", momentary=True),
                           kit.flat_button(zoom_in, host.p("act_zoom_in"), "zoom_in", name="zoom in", momentary=True),
                           kit.captioned_dropdown((742, TOP, 114, CONTROL), host.p("view_range"), "Range", "range"),
                           kit.captioned_dropdown((868, TOP, 114, CONTROL), host.p("view_zoom"), "Zoom", "zoom"),
                           kit.drawn_button((994, TOP, CONTROL, CONTROL), host.p("act_view_fit"), "fit", name="fit", momentary=True),
                           kit.drawn_button((1046, TOP, CONTROL, CONTROL), host.p("view_fullscreen"), "fullscreen", name="fullscreen")], more, 0, 2)
    # Multi lives beside Split unless fullscreen hides the band panel.
    full_multi = kit.drawn_button((996, TOP, 90, CONTROL), host.p("view_multi"), "layers", "Multi", name="multi select")
    kit.visible_when([full_multi], host.p("view_fullscreen"), 1, 2)
    c += kit.visible_when([kit.drawn_button((626, TOP, 90, CONTROL), host.p("view_piano"), "keys", "Snap", name="piano snap"),
                           kit.dropdown((728, TOP, 80, CONTROL), host.p("view_scale_root"), "scale root"),
                           kit.dropdown((820, TOP, 164, CONTROL), host.p("view_scale"), "scale"), full_multi], more, 1, 2)
    c += [kit.drawn_button((1098, TOP, CONTROL, CONTROL), more, "dots", name="more")]
    below = len(c)   # everything from here on is hidden while the graph is fullscreen (the toolbar stays)
    c += chips_row(kit, host)
    c += panel(kit, EDGE, RIGHT - EDGE)
    c += band_buttons(kit, host)
    c += band_dials(kit, host, DIALS_X, 96)
    types = binding_names(r"types")
    x, y = 496, ROWS[1] + CAPTION
    c += kit.field(x, ROWS[0], 228, "Filter type", *kit.filter_dropdown((x, ROWS[0] + CAPTION, 228, CONTROL), host.selected("filterType"), types, "filter type"))
    # The slope applies to Bell, Shelves, Cuts and BandPass; Brickwall applies to LowCut/HighCut only.
    low, high = types.index("LowCut"), types.index("HighCut")
    notch, ap, tilt_f = types.index("Notch"), types.index("AllPass"), types.index("FlatTilt")
    c += [kit.label((x, ROWS[1], 228, CAPTION), "SLOPE", 14)]
    for first, last in ((0, high), (types.index("BandPass"), types.index("BandPass")), (types.index("TiltShelf"), types.index("TiltShelf"))):
        c += kit.visible_when([kit.dropdown((x, y, 124, CONTROL), host.selected("cutSlopeFine"), "slope")], host.selected("filterType"), first, len(types), last)
    c += kit.visible_when([kit.picture_button((x + 132, y, 96, CONTROL), host.p("selected_cutMode"), "Brickwall", name="brickwall")], host.selected("filterType"), low, len(types), high)
    for idx in (notch, ap, tilt_f):
        c += kit.visible_when([kit.label((x, y, 228, CONTROL), "No slope for this type", 15, "text.muted", name="no slope")], host.selected("filterType"), idx, len(types), idx)
    x = 736
    c += kit.field(x, ROWS[0], 186, "Routing", kit.dropdown((x, ROWS[0] + CAPTION, 186, CONTROL), host.selected("placement"), "routing"))
    c += kit.field(x, ROWS[1], 186, "Split into", *kit.radio(x, y, 186, host.choices["split_mode"], host.p("split_mode")))
    c += phase_fields(kit, host, 958, 190)
    x, width = 1160, RIGHT - EDGE - 1160
    c += kit.field(x, ROWS[0], width, "Edit", kit.drawn_button((x, ROWS[0] + CAPTION, width, CONTROL), host.p("act_band_split"), "split", "Split", name="split", momentary=True))
    c += kit.field(x, ROWS[1], width, "Select", kit.drawn_button((x, y, width, CONTROL), host.p("view_multi"), "layers", "Multi", name="multi"))
    kit.visible_when(c[below:], host.p("view_fullscreen"), 0, 2)
    return c


def page_dynamic(kit, host):
    c = toolbar(kit, host)
    switch, shown = view_switch(kit, host, 324, "view_dynamic")
    c += switch
    c += chips_row(kit, host)
    c += panel(kit, EDGE, RIGHT - EDGE)
    first, width1 = 838, 132
    second, width2 = 978, 190
    cell = 82
    groups = (106, 472)   # each group leaves its corner to the host's Q mark
    def dials(specs):
        return [part for x, start in zip(groups, (0, 4)) for part in dial_row(kit, x, specs[start:start + 4], cell)]
    # View 0: the selected band's dynamic EQ (engine setters; one host parameter per slot, aliased by selected_dynamic_*), then the sidechain.
    # The sidechain is internal only: the MPC SDK gives an effect exactly two audio inputs and no sidechain bus (framework/mpc_plugin.h ProcessContext).
    eq = band_readout(kit, host, 424)
    eq += [kit.picture_button((24, ICON_ROWS[0], CONTROL, CONTROL), host.selected("dynamic_enabled"), icon="power", name="dynamic power"),
           kit.drawn_button((24, ICON_ROWS[1], CONTROL, CONTROL), host.p("selected_solo"), "solo", name="solo"),
           kit.drawn_button((24, ICON_ROWS[2], CONTROL, CONTROL), host.p("sidechain_listen"), "listen", name="listen")]
    eq += kit.field(first, ROWS[0], width1, "Mode", *kit.radio(first, ROWS[0] + CAPTION, width1, host.choices["selected_dynamic_mode"], host.p("selected_dynamic_mode")))
    eq += kit.field(first, ROWS[1], width1, "Detector", *kit.radio(first, ROWS[1] + CAPTION, width1, host.choices["selected_dynamic_detector"], host.p("selected_dynamic_detector")))
    eq += kit.field(second, ROWS[0], width2, "Trigger", *kit.radio(second, ROWS[0] + CAPTION, width2, host.choices["selected_dynamic_trigger"], host.p("selected_dynamic_trigger")))
    eq += kit.field(second, ROWS[1], width2, "Auto", *kit.toggles(second, ROWS[1] + CAPTION, width2, (
        ("Threshold", host.p("selected_dynamic_autoThreshold"), "auto threshold"), ("Timing", host.p("selected_dynamic_autoTiming"), "auto timing"))))
    eq += dials([(caption, host.selected("dynamic_" + key), polarity) for caption, key, polarity in (
        ("Threshold", "thresholdDb", "UniPolar"), ("Range", "rangeDb", "BiPolar"), ("Ratio", "ratio", "UniPolar"), ("Knee", "kneeDb", "UniPolar"),
        ("Attack", "attackMs", "UniPolar"), ("Release", "releaseMs", "UniPolar"), ("SC HPF", "hpf", "UniPolar"), ("SC LPF", "lpf", "UniPolar"))])
    eq += kit.dial(1176, ROW, host.selected("dynamic_stereoLink"), "Link", "UniPolar", 80)
    c += shown(0, eq)
    # View 1: spectral dynamics (stopped-only FFT size; the thresholds are live).
    sp_first, sp_second, sp_width = 838, 1051, 205
    sp = [kit.picture_button((24, ICON_ROWS[0], CONTROL, CONTROL), host.p("spectral_enabled"), icon="power", name="spectral power"),
          kit.drawn_button((24, ICON_ROWS[2], CONTROL, CONTROL), host.p("spectral_delta"), "listen", name="spectral delta")]
    sp += kit.field(sp_first, ROWS[0], sp_width, "Timing", *kit.radio(sp_first, ROWS[0] + CAPTION, sp_width, ("Manual", "Auto"), host.p("spectral_autoTiming")))
    sp += kit.field(sp_first, ROWS[1], sp_width, "FFT size", kit.dropdown((sp_first, ROWS[1] + CAPTION, sp_width, CONTROL), host.p("spectral_fft"), "spectral fft"))
    sp += kit.field(sp_second, ROWS[0], sp_width, "Auto", *kit.toggles(sp_second, ROWS[0] + CAPTION, sp_width, (
        ("Threshold", host.p("spectral_autoThreshold"), "adaptive"), ("Range", host.p("spectral_autoRange"), "auto range"))))
    sp += kit.field(sp_second, ROWS[1], sp_width, "Channels", *kit.toggles(sp_second, ROWS[1] + CAPTION, sp_width, (("Stereo Link", host.p("spectral_stereoLink"), "spectral stereo link"),)))
    sp += dials([(caption, host.p("spectral_" + key), polarity) for caption, key, polarity in (
        ("Threshold", "thresholdDb", "BiPolar"), ("Range", "rangeDb", "BiPolar"), ("Density", "density", "UniPolar"), ("Tilt", "tilt", "BiPolar"),
        ("Attack", "attackMs", "UniPolar"), ("Release", "releaseMs", "UniPolar"), ("From", "lowHz", "UniPolar"), ("To", "highHz", "UniPolar"))])
    c += shown(1, sp)
    return c


def analyzer_controls():
    """{mode: (lists, dials, dials in the second list column)}, each [(caption, id without analyzer_)].
    AnalyzerScene feeds the time views post-EQ samples, history the smoothed post spectrum, RTA the unsmoothed power bins and Stereo Frequency a separate
    mid/side FFT. Tilt, peak hold and compare affect Spectrum only."""
    fft = (("FFT size", "fft_size"), ("Window", "window"))
    level = (("Range", "range"),)
    history = level + (("Smoothing", "smoothing"), ("Speed", "speed"))
    return {
        "Spectrum": (fft + (("Source", "source"), ("Compare", "compare")), level + (("Smoothing", "smoothing"), ("Tilt", "tilt")), ()),
        "RTA": (fft + (("Bands/oct", "rta_resolution"), ("Weighting", "rta_weighting")), level + (("Average", "rta_average"),), ()),
        "Spectrogram": (fft + (("Palette", "palette"),), history, ()),
        "Waterfall": (fft, history, (("Decay", "decay"), ("Depth", "angle"))),
        "Stereo Frequency": (fft, level, ()),
        "Goniometer": ((), (), ()),
        "Waveform": ((), (), ()),
    }


def analyzer_qlinks(host):
    """Knobs 1 - 3 are the dials of the mode, 5 - 8 its lists column by column (the Waterfall's two extra dials stand in the second column)."""
    knobs = {}
    controls = analyzer_controls()
    for step, mode in enumerate(host.choices["analyzer_mode"]):
        lists, dials, extra = controls[mode]
        for knob, (_, key) in [*enumerate(dials, 1), *enumerate(lists, 5), *enumerate(extra, 7)]:
            knobs.setdefault(knob, []).append((f"analyzer_{key}", "analyzer_mode", step, step))
    return knobs


def page_analyzer(kit, host):
    modes = host.choices["analyzer_mode"]
    c = toolbar(kit, host)
    c += kit.radio(90, TOP, 826, modes, host.p("analyzer_mode"))
    c.append(kit.picture_button((928, TOP, 88, CONTROL), host.p("analyzer_freeze"), "Freeze", name="freeze"))
    c += panel(kit, EDGE, 668)
    # Three dials from the left, then two columns of lists. The two dials that only the Waterfall has take the free second column.
    controls, columns = analyzer_controls(), (336, 508)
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
        menus, dials, extra = controls[mode]
        parts = []
        if mode == "Spectrum":
            parts.append(kit.picture_button((1028, TOP, 110, CONTROL), host.p("analyzer_hold"), "Peak Hold", name="hold"))
        if not menus:
            # These displays are fixed. Show their signal paths without
            # suggesting that the unrelated FFT controls change them.
            legend = "Horizontal: Side     Vertical: Mid" if mode == "Goniometer" else "Upper: Left     Lower: Right"
            parts += kit.field(36, ROWS[0], 632, "After the EQ", kit.label((36, ROWS[0] + CAPTION, 632, CONTROL), legend, 24, "text.value"))
        c += kit.visible_when(parts, host.p("analyzer_mode"), index, len(modes))
        for i, (caption, key) in enumerate(menus):
            x, y = columns[i // 2], ROWS[i % 2]
            shared(kit.field(x, y, 160, caption, kit.dropdown((x, y + CAPTION, 160, CONTROL), host.p("analyzer_" + key), caption.lower())), 0, i, menus[i], index)
        for column, row, left, cell in ((1, dials, 24, DIAL_CELL), (2, extra, columns[1], DIAL)):
            for i, (caption, key) in enumerate(row):
                shared(kit.dial(left + i * cell, ROW, host.p("analyzer_" + key), caption, "BiPolar" if key == "tilt" else "UniPolar", cell), column, i, row[i], index)
    c += panel(kit, 692, 576)
    # EQ Match, in the order of its use. The capture buttons stay on until the next press: the host writes a ResetOnGestureEnd button only when the finger
    # lifts (1 and 0 in the same millisecond, Key 61), so a capture cannot last for the time of a touch.
    left, right, width = 704, 838, 126
    c += [kit.picture_button((left, ICON_ROWS[0], width, CONTROL), host.p("match_capture_source"), "Match Source", name="capture source"),
          kit.picture_button((right, ICON_ROWS[0], width, CONTROL), host.p("match_capture_reference"), "Match Ref", name="capture reference"),
          kit.captioned_dropdown((left, ICON_ROWS[1], width, CONTROL), host.p("match_reference_input"), "Ref input", "reference input"),
          kit.picture_button((right, ICON_ROWS[1], width, CONTROL), host.p("match_generate"), "Generate", name="generate", momentary=True),
          kit.picture_button((left, ICON_ROWS[2], width, CONTROL), host.p("match_apply"), "Apply", name="apply", momentary=True),
          kit.picture_button((right, ICON_ROWS[2], width, CONTROL), host.p("match_clear"), "Clear", name="clear", momentary=True)]
    c += dial_row(kit, 988, [(caption, host.p("match_" + key), "UniPolar") for caption, key in (("Bands", "bands"), ("Smooth", "smoothing"), ("Amount", "amount"))], 89)
    return c


def page_stereo(kit, host):
    c = toolbar(kit, host)
    switch, shown = view_switch(kit, host, 224, "view_stereo", 90)
    c += switch
    # Global view: width / balance / mid and side gain, then the channel tools and the output monitor (OutputProcessing monitor: L, R, M, S on both channels).
    half = (RIGHT - 2 * EDGE) // 2
    left, right, inner = 2 * EDGE, 3 * EDGE + half, half - 2 * EDGE
    g = panel(kit, EDGE, half) + panel(kit, RIGHT - half, half)
    cell = (left + inner - DIALS_X) // 4   # the dials of both views stand at the same places
    g += dial_row(kit, DIALS_X, [(caption, host.page("STEREO", key), polarity) for caption, key, polarity in (
        ("Width", "width", "UniPolar"), ("Balance", "balance", "BiPolar"), ("Mid gain", "midGainDb", "BiPolar"), ("Side gain", "sideGainDb", "BiPolar"))], cell)
    half_field = (inner - EDGE) // 2
    g += kit.field(right, ROWS[0], half_field, "Mode", *kit.radio(right, ROWS[0] + CAPTION, half_field, ("Stereo", "Mono"), host.p("stereo_mono")))
    swap = right + half_field + EDGE
    g += kit.field(swap, ROWS[0], half_field, "Channels", *kit.toggles(swap, ROWS[0] + CAPTION, half_field, (("Swap L / R", host.page("STEREO", "swap"), "swap"),)))
    g += kit.field(right, ROWS[1], inner, "Monitor", *kit.radio(right, ROWS[1] + CAPTION, inner, host.choices["stereo_monitor"], host.p("stereo_monitor")))
    c += shown(0, g)
    # Per-band view: the dials of the selected band as on EQ (half of a split pair is set here), then its routing, the split and the link of the pair.
    b = panel(kit, EDGE, half) + panel(kit, RIGHT - half, half) + band_buttons(kit, host)
    b += band_dials(kit, host, DIALS_X, cell)
    x = right
    b += kit.field(x, ROWS[0], inner, "Routing", *kit.radio(x, ROWS[0] + CAPTION, inner, binding_names(r"placementNames"), host.selected("placement")))
    split, y = 110, ROWS[1]   # the two choices share what the Split button leaves
    choice = (inner - split - 2 * EDGE) // 2
    b += kit.field(x, y, choice, "Split into", *kit.radio(x, y + CAPTION, choice, host.choices["split_mode"], host.p("split_mode")))
    x += choice + EDGE
    b += kit.field(x, y, split, "Edit", kit.drawn_button((x, y + CAPTION, split, CONTROL), host.p("act_band_split"), "split", "Split", name="split", momentary=True))
    x += split + EDGE
    b += kit.field(x, y, choice, "Split pair", *kit.radio(x, y + CAPTION, choice, ("Independent", "Linked"), host.p("stereo_link")))
    c += shown(1, b)
    return c


def page_output(kit, host):
    c = toolbar(kit, host)
    switch, shown = view_switch(kit, host, 224, "view_output", 90)
    c += switch
    c += [kit.drawn_button((338, TOP, 96, CONTROL), host.p("out_delta"), "listen", "Delta", name="eq delta")]
    # The balance is on STEREO only: one function, one place.
    main = panel(kit, EDGE, 612)
    main += dial_row(kit, 32, (("Input gain", host.page("OUTPUT", "inputGainDb"), "BiPolar"), ("Output gain", host.page("OUTPUT", "outputGainDb"), "BiPolar"),
                               ("Gain Scale", host.p("out_gainScale"), "UniPolar")), 90)
    # Auto gain: Estimated (from the EQ response) or Measured (capture: switch Measure on, play, switch it off).
    x, y = 310, ROWS[0] + CAPTION
    main += kit.field(x, ROWS[0], 300, "Auto gain", kit.picture_button((x, y, 100, CONTROL), host.p("out_autoGain"), "On", name="auto gain"),
                      kit.value((x + 108, y, 84, CONTROL), host.p("out_autoGainDb"), 18, "text.value", name="auto gain value"),
                      kit.picture_button((x + 200, y, 100, CONTROL), host.p("out_autoGainCapture"), "Measure", name="measure"))
    y = ROWS[1] + CAPTION
    main += kit.field(x, ROWS[1], 192, "Auto gain from", *kit.radio(x, y, 192, host.choices["out_autoGainMode"], host.p("out_autoGainMode")))
    main += kit.field(x + 204, ROWS[1], 96, "Polarity", *kit.toggles(x + 204, y, 96, (("Invert", host.page("OUTPUT", "polarity"), "polarity"),)))
    # The limiter's power button sits in the panel corner, like the band power button; the title stands beside it.
    x = 648
    main += panel(kit, x - EDGE, RIGHT - x + EDGE)
    main += [kit.picture_button((x, ROW, CONTROL, CONTROL), host.p("limiter_enabled"), icon="power", name="limiter power"),
             kit.label((x + CONTROL + PAIR, ROW, 82, CONTROL), "LIMITER", 16)]
    main += kit.field(x, ROWS[1], 130, "Peak mode", *kit.radio(x, ROWS[1] + CAPTION, 130, [text.split()[0] for text in host.choices["limiter_mode"]], host.p("limiter_mode")))
    main += kit.dial(x + 130 + EDGE, ROW, host.p("limiter_channelLink"), "Link", "UniPolar", DIAL)
    main += dial_row(kit, 904, [(caption, host.p("limiter_" + key), polarity) for caption, key, polarity in (
        ("Threshold", "thresholdDb", "BiPolar"), ("Ceiling", "ceilingDb", "BiPolar"), ("Release", "releaseMs", "UniPolar"), ("Lookahead", "lookaheadMs", "UniPolar"))], 88)
    c += shown(0, main)
    # Advanced view: stopped-only phase design, character, oversampling (anti-aliasing of the character stage) and the dither of the final quantization.
    adv = panel(kit, EDGE, 612) + phase_fields(kit, host, 34, 190)
    x, y = 236, ROWS[1] + CAPTION
    adv += kit.field(x, ROWS[0], 374, "Character", *kit.radio(x, ROWS[0] + CAPTION, 374, host.choices["out_character"], host.p("out_character")))
    adv += kit.field(x, ROWS[1], 374, "Oversampling", *kit.radio(x, y, 374, host.choices["out_oversampling"], host.p("out_oversampling")))
    # The dither stands where the Main view has the limiter's peak mode, so the bank keeps its place. Beside it the processing latency reported to the host
    # (read-only parameters written by the plugin; the toolbar has the total in ms).
    x = 648
    adv += panel(kit, x - EDGE, RIGHT - x + EDGE)
    adv += kit.field(x, ROWS[1], 210, "Dither (bits)", *kit.radio(x, y, 210, ("Off", "16", "24"), host.p("out_dither")))
    for x, y, width, caption, ident in ((x, ROWS[0], 210, "Total delay", "adv_latency"), (904, ROWS[0], 170, "From phase", "adv_latency_phase"),
                                        (1086, ROWS[0], 170, "From oversampling", "adv_latency_character"), (904, ROWS[1], 170, "From spectral", "adv_latency_spectral"),
                                        (1086, ROWS[1], 170, "From limiter / other", "adv_latency_other")):
        adv += kit.field(x, y, width, caption, kit.value((x, y + CAPTION, width, CONTROL), host.p(ident), 20, "text.value", "left verticallyCentred", caption))
    c += shown(1, adv)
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


def qlink_targets(host, tab):
    """{knob: [(id or None, gate id or None, first step, last step)]} of a tab."""
    table = {**QLINKS[tab], **(analyzer_qlinks(host) if tab == "ANALYZER" else {})}
    return {knob: [(row, None, 0, 0) if isinstance(row, str) else row for row in table[knob]] for knob in sorted(table)}


def qlinks_for(host, tab):
    """A knob that ever has a target holds its own parameter (HostView.h qLinkBase), any other none."""
    used = qlink_targets(host, tab)
    return {f"Q-Link {n}": host.index[f"q_{tab.lower()}_{n}"] if n in used else -1 for n in range(1, 17)}


def qlinks_header(kit, host):
    """QLinkTargets.h: the rows of QLINKS as numbers. steps = values of a stepped target, 0 = continuous."""
    integers = host_integers()
    def steps(ident):
        strings = kit.choices.get(host.p(ident))
        return len(strings) if strings else integers.get(ident, 2 if ident in host.flags else 0)
    types = binding_names(r"types")
    if (types.index("LowCut"), types.index("HighCut")) != CUTS or types.index("FlatTilt") != TILT[0]:
        raise ValueError("QLINKS: the order of the filter types changed")
    rows = []
    for t, tab in enumerate(TABS):
        for knob, targets in qlink_targets(host, tab).items():
            for ident, gate, first, last in targets:
                target = -1 if ident is None else host.index[ident]
                condition = "-1,0,0,0" if gate is None else f"{host.index[gate]},{first},{last},{steps(gate)}"
                rows.append(f" {{{t * 16 + knob - 1},{target},{condition},{steps(ident) if ident else 0}}},   // {tab} {knob}: {ident or 'none'}" + (f" ({gate} {first}-{last})" if gate else ""))
    return ("#pragma once\n// Generated by tools/generate-eq-skin.py from QLINKS (do not edit): what the knob of a tab turns, see QLinks.h.\n"
            "namespace synthyboy::mpc {\ninline constexpr QLinkRow qLinkRows[]={\n" + "\n".join(rows) + "\n};\n}\n")


def replacement_strings(host):
    out = {}
    types, placements = binding_names(r"typeNames"), binding_names(r"placementNames")
    out[host.selected("filterType")] = types
    out[host.selected("placement")] = placements
    for ident, strings in host.choices.items():
        out[host.p(ident)] = strings
    out[host.p("limiter_mode")] = host.choices["limiter_mode"]
    out[host.selected("band")] = [str(band) for band in range(1, CHIP_BANDS + 1)]   # one click of the data wheel on the Band dial is one band
    return out


def drop_unused(kit, tabs, stage):
    """Leaves out the definitions and pictures that no tab reaches: kit pictures of unused states."""
    kept, queue = {}, list(tabs.values())
    while queue:
        text = json.dumps(queue.pop())
        for name in set(re.findall(r'"(?:type|additionalData)": "([^"]*)"', text)) & kit.defs.keys() - kept.keys():
            kept[name] = kit.defs[name]
            queue.append(kept[name])
    kit.defs = kept
    text = json.dumps([list(tabs.values()), kept])
    for picture in stage.iterdir():
        if f'"{picture.name}"' not in text:
            picture.unlink()


def build(mpckit, stage):
    host = Host()
    overlay = overlay_pages()
    kit = Kit(mpckit, stage)
    kit.choices = replacement_strings(host)
    kit.list_gate = lambda k: host.p(f"view_list_{k}")
    files = {}
    tab_files = {}
    for number, tab in enumerate(TABS, 1):
        kit.tab_index = number - 1
        controls = kit.q_banks(host, tab, kit.focus_stops(host, PAGES[tab](kit, host)))

        if tab == "EQ":   # the banks of the panel are not there while the graph fills the page
            controls.append(kit.frame_off("Q-Link frame off, fullscreen", f"IndexedEnabling/1/2/{host.p('view_fullscreen')}"))
        components = controls + overlay_hooks(kit, host, tab, overlay[tab], overlay.get("EQ FULL"))
        for entry in components:   # MpcKit panel titles are Text labels too: bind their Data handle like the kit labels above
            if entry["componentData"]["type"] == "Label" and entry["componentData"]["data"].get("type") == "Text" and not entry["handle remapping"]["map"]:
                entry["handle remapping"] = {"version": 1, "map": [{"key": "Data", "value": "Parameter 0"}]}
        fill = {"version": 1, "colour": kit.argb("surface.canvas"), "image": ""}
        tui = {"version": 1, "tabName": tab, "componentDefinition": {
            "version": 2, "actions": [], "backgroundData": {"version": 1, "focussed": fill, "unfocussed": dict(fill)},
            "ignoreMousePresses": False, "disableCoarseDataWheel": False, "componentsData": components},
            "qlinkBoundsData": ["%d %d %d %d" % area for area in QLINK_AREAS[tab]]}   # required key of a version 1 tab (SDK docs/ui-reference.md 3.5); a missing key fails the whole TUI.json
        tab_files[f"tab{number:02d}/screen01.json"] = {"tui": tui, "qlinks": {"Bank Direction": "Row", "Q-Links": qlinks_for(host, tab)}}
    kit.list_popups(host)
    drop_unused(kit, tab_files, stage)
    strings = {**kit.choices, **{kit.list_gate(k): LIST_GATE for k in kit.lists.values()}}
    replacements = [{"key": k, "value": v} for k, v in sorted(strings.items(), key=lambda kv: int(kv[0].split()[1]))]
    common = {"pageData": {"version": 1, "componentDefinitions": {"version": 2, "importFiles": [],
              "localComponentDefinitions": [{"key": k, "value": v} for k, v in sorted(kit.defs.items())]},
              "replacementStrings": [{"key": k, "value": v} for k, v in ((r["key"], r["value"]) for r in replacements)], "info": INFO}}
    files["layout.json"] = {"formatVersion": 1, "format": "modular"}
    files["tui-common.json"] = common
    program = {f"Q-Link {n}": host.index[ident] for n, ident in enumerate(PROGRAM_QLINKS, 1)}
    files["qlinks-common.json"] = {"version": 4, "info": {"version": 1, "type": "CompleteDescription"}, "Screen Mode Q-Links": {"version": 4}, "Program Mode Q-Links": program}
    files.update(tab_files)
    files["@header"] = targets_header(kit)
    files["@qlinks"] = qlinks_header(kit, host)
    return files


def targets_header(kit):
    """ChoiceListTargets.h: the parameter that list k edits and the number of its choices."""
    body = ",".join(handle.split()[1] for handle in kit.lists)
    counts = ",".join(str(len(kit.choices[handle])) for handle in kit.lists)
    return ("#pragma once\n// Generated by tools/generate-eq-skin.py (do not edit): the host parameter of every dropdown list of the skin, list id k = entry k - 1.\n"
            "namespace synthyboy::mpc {\ninline constexpr int choiceListTargets[]={" + body + "};\n"
            "inline constexpr int choiceListCounts[]={" + counts + "};\ninline constexpr int choiceListCount=" + str(len(kit.lists)) + ";\n}\n")


def studio_colors_header(style):
    colors = [f"inline constexpr uint32_t {role} = 0x{(token if token.startswith('#') else style.color(token))[1:]}ffu;"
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
    return json.dumps(value, indent=2).replace(f'"{OVERLAY_BASE}"', '"version"') + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--mpckit", required=True, type=Path, help="pinned MpcKit checkout (read only)")
    parser.add_argument("--out", type=Path, default=ROOT / "skin", help="skin source directory (default skin/)")
    parser.add_argument("--check", action="store_true", help="write nothing; print a diff and exit 1 if the output differs")
    args = parser.parse_args()
    out = args.out.resolve()
    # Exporting a preview must never update the source tree's host binding.
    preview = out != (ROOT / "skin").resolve()
    headers = {(out / path.name if preview else path): key for path, key in ((TARGETS_H, "@header"), (QLINK_TARGETS_H, "@qlinks"))}
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp) / "resources"
        stage.mkdir()
        files = build(args.mpckit.resolve(), stage)
        headers = {path: files.pop(key) for path, key in headers.items()}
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
        differences += [path.name for path, text in headers.items() if not path.is_file() or path.read_text() != text]
        if not preview and (not STUDIO_COLORS_H.is_file() or STUDIO_COLORS_H.read_text() != studio_header):
            differences.append(STUDIO_COLORS_H.name)
        if args.check:
            print("\n".join(differences) if differences else "skin is up to date")
            return 1 if differences else 0
        for path, text in headers.items():
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text)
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
