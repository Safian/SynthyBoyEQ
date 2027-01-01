#!/usr/bin/env python3
"""Targeted checks of tools/generate-eq-skin.py.

usage: test-generate-eq-skin.py --mpckit MPCKIT_DIR   (or MPCKIT=DIR in the environment)
Checks: params.lock is the same ordered list HostParams.h registers; every generated `Parameter N` exists and is not the reserved
index; the Overlay Instance handle is the index of overlay_instance; the band colour bars bind the right ids; in every view each Q-Link turns a control that
stands in its bank's area, and the cursor starts at the top left; marker and instance rectangles / pictures equal AnalyzerPages in MpcKitAnalyzer.h; no
native control overlaps a GPU overlay rectangle; the committed skin/ equals the generator output.
"""
import copy
import importlib.util
import itertools
import json
import os
import re
import sys
import tempfile
import unittest
from unittest.mock import patch
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
spec = importlib.util.spec_from_file_location("generate_eq_skin", HERE / "generate-eq-skin.py")
gen = importlib.util.module_from_spec(spec)
spec.loader.exec_module(gen)
preview_spec = importlib.util.spec_from_file_location("preview_eq_skin", HERE / "preview-eq-skin.py")
preview = importlib.util.module_from_spec(preview_spec)
preview_spec.loader.exec_module(preview)
MPCKIT = None


def generated():
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        return gen.build(MPCKIT, stage)


def handles(value):
    """Every `Parameter N` index named anywhere in a JSON value, except the Data handle of fixed-text labels (they show no value; the kit binds them to the
    reserved index 0 only so that the handle resolves, which the XL host needs to draw them)."""
    def strip(v):
        if isinstance(v, dict):
            if v.get("componentData", {}).get("data", {}).get("type") == "Text" and "handle remapping" in v:
                v = {k: x for k, x in v.items() if k != "handle remapping"}
            return {k: strip(x) for k, x in v.items()}
        if isinstance(v, list):
            return [strip(x) for x in v]
        return v
    return [int(n) for n in re.findall(r"Parameter (\d+)", json.dumps(strip(value)))]


def dial_text(a, b):
    """True when one of the two is a dial cell and the other its own caption or value, inside the cell."""
    for (cell, box), (text, inner) in ((a, b), (b, a)):
        dial = re.fullmatch(r"(.+) dial", cell)
        if dial and re.fullmatch(rf"{re.escape(dial[1].upper())}|{re.escape(dial[1])} value(| band \d+)", text):
            return box[0] <= inner[0] and box[1] <= inner[1] and inner[2] <= box[2] and inner[3] <= box[3]
    return False


def handle_text(handle):
    """A handle without the wrappers that keep its parameter."""
    return re.sub(r"^(?:Invert/|ResetOnGestureEnd/)+", "", handle or "")


def visibility(item):
    """Allowed steps of each handle. Multiple invalidation gates must all pass."""
    allowed = {}
    for gate in item["bounds"].get("additionalInvalidatingHandles", []):
        if gate.startswith("IndexedEnabling/"):
            _, low, count, handle = gate.split("/", 3)
            high = low
        else:
            kind, low, high, count, handle = gate.split("/", 4)
            assert kind == "RangedEnabling", gate
        assert 0 <= int(low) <= int(high) < int(count), gate
        allowed.setdefault(handle, set(range(int(count)))).intersection_update(range(int(low), int(high)+1))
        assert allowed[handle], gate
    return allowed


class HostTable(unittest.TestCase):
    def test_lock_matches_host_params_header(self):
        host = gen.Host()
        text = gen.HOST_PARAMS_H.read_text()
        head, _, tail = text.partition("// Graph view and chip row")
        view_ids = re.findall(r'^\s*(?:flt|logarithmic|norm|integer|flag|choice)\("(\w+)",', tail, re.M)
        literals = [i for i in re.findall(r'^\s*(?:flt|logarithmic|norm|integer|flag|choice)\("(\w+)",', head, re.M) if i != "reserved"]
        fields = [f["key"] for f in host.bands]
        expected = ["reserved"] + [f"b{s}_{k}" for s in range(1, 25) for k in fields]
        expected += [f"{f['tab']}_{f['key']}" for f in host.pages]
        expected += literals[:1] + [f"selected_{k}" for k in fields]
        rest = literals[1:]
        cut = rest.index("match_amount") + 1
        expected += rest[:cut]
        expected += [f"d{s}_{f['key']}" for s in range(2, 25) for f in host.pages[:7]]
        expected += rest[cut:]
        # per-slot extras (HostActions.h table): dynamic options are d<N>_ ids
        ids = re.findall(r'\{"\w+","\w+","(\w+)","[^"]+",\d+\}', (gen.ADAPTER / "include/SDKAdapter/HostActions.h").read_text())
        expected += [f"d{s}_{name}" for s in range(1, 25) for name in ids]
        self.assertEqual(expected, list(host.index)[:503], "params.lock differs from the HostParams.h registration order")
        # advanced block (AdvancedHostFields.def): global parameters, then the selected-slot aliases, then the per-slot values (slot-major)
        params, slots = [], []
        for line in gen.ADVANCED_DEF.read_text().splitlines():
            quoted = re.findall(r"\"([^\"]*)\"", line)
            if line.startswith("ADV_PARAM("):
                params.append(quoted[0])
            elif line.startswith("ADV_SLOT("):
                slots.append((quoted[0], quoted[1], quoted[2]))
        expected += params + [s[0] for s in slots] + [f"{prefix}{n}_{key}" for n in range(1, 25) for _, prefix, key in slots]
        self.assertEqual(expected, list(host.index)[:663], "params.lock differs from the HostParams.h / AdvancedHostFields.def registration order")
        list_keys = ([f"view_list_{k}" for k in range(1, gen.LIST_SLOTS + 1)] + [f"view_list_row_{r}" for r in range(1, gen.LIST_ROWS + 1)] +
                     ["view_list_prev", "view_list_next", "view_list_page"])
        knobs = [f"q_{tab.lower()}_{k}" for tab in gen.TABS for k in range(1, 17)]
        ext = ["out_delta", "selected_dynamic_stereoLink"] + [f"d{s}_stereoLink" for s in range(1, 25)]
        self.assertEqual(expected + view_ids[:-10] + list_keys + view_ids[-7:-3] + knobs + ext + view_ids[-1:], list(host.index))
        self.assertEqual(host.index["out_delta"], 803)
        self.assertEqual(host.index["selected_dynamic_stereoLink"], 804)
        self.assertEqual(host.index["d24_stereoLink"], 828)
        self.assertEqual(host.index["act_view_fit"], 829)
        self.assertEqual(host.index["view_range"], 663)
        self.assertEqual(host.index["out_gainScale"], 503)
        self.assertEqual(host.index["view_list_1"], 682)
        self.assertFalse(any(key.endswith("_cutSlope") for key in host.index))
        self.assertEqual(host.index["act_undo"], 367)
        self.assertEqual(host.index["selected_band"], 161)
        self.assertEqual(host.index["overlay_instance"], 168)


class GeneratedSkin(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.files = generated()
        cls.host = gen.Host()
        cls.pages = gen.overlay_pages()
        cls.definitions = {d["key"]: d["value"] for d in cls.files["tui-common.json"]["pageData"]["componentDefinitions"]["localComponentDefinitions"]}
        cls.raw = {name: cls.files[f"tab{n:02d}/screen01.json"] for n, name in enumerate(gen.TABS, 1)}
        cls.flat = {name: cls.without_groups(screen) for name, screen in cls.raw.items()}

    @classmethod
    def without_groups(cls, screen):
        """The tab with every stop of buttons replaced by its buttons (page coordinates, page handles, the gates of the stop and the button), and every list
        without the strip over its caption."""
        screen = copy.deepcopy(screen)
        parts = []
        for item in screen["tui"]["componentDefinition"]["componentsData"]:
            kind = item["componentData"]["type"]
            x, y, w, h = map(int, item["bounds"]["bounds"].split())
            if not kind.startswith(("focusGroup_", "focusButton_")):
                if kind.endswith(gen.CAPTIONED):
                    item["bounds"]["bounds"] = f"{x} {y + gen.CAPTION} {w} {h - gen.CAPTION}"
                if kind != "qLinkFrameOff" and not re.fullmatch(r"band \d+ touch", item["componentData"]["name"]):
                    parts.append(item)
                continue
            mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
            children = copy.deepcopy(cls.definitions[kind]["componentsData"])
            for button in itertools.takewhile(lambda c: c["componentData"]["type"] == "Button", children):
                bx, by, bw, bh = map(int, button["bounds"]["bounds"].split())
                gates = item["bounds"].get("additionalInvalidatingHandles", []) + button["bounds"].get("additionalInvalidatingHandles", [])
                button["bounds"].update(bounds=f"{x + bx} {y + by} {bw} {bh}", additionalInvalidatingHandles=gates)
                data = button["componentData"]["data"]
                data["handleName"] = mapping[data["handleName"]]
                if kind.startswith("focusButton_"):
                    button["componentData"]["name"] = item["componentData"]["name"]
                parts.append(button)
        screen["tui"]["componentDefinition"]["componentsData"] = parts
        return screen

    def tabs(self):
        return self.flat

    def test_every_bound_index_exists(self):
        count = len(self.host.index)
        for name, value in self.files.items():
            for index in handles(value):
                self.assertLess(index, count, name)
                self.assertNotEqual(index, 0, f"{name} binds the reserved host parameter")
        for tab, screen in self.tabs().items():
            self.assertTrue(handles(screen["tui"]), tab)
        for entry in self.files["tui-common.json"]["pageData"]["replacementStrings"]:
            ident = list(self.host.index)[int(entry["key"].split()[1])]
            self.assertTrue(ident.endswith(("filterType", "placement")) or ident == "selected_band" or ident in self.host.flags
                            or ident in self.host.choices or re.fullmatch(r"view_list_\d+", ident), ident)

    def test_page_level_text_labels_resolve_their_handle(self):
        # A Text label placed directly on a tab is bound through its entry like every top-level widget (SDK ui-reference 4.4/4.5):
        # without the remap the XL host drew none of the captions (photographed 2026-12-17).
        count = 0
        for tab, screen in self.tabs().items():
            for entry in screen["tui"]["componentDefinition"]["componentsData"]:
                if entry["componentData"]["type"] == "Label" and entry["componentData"]["data"].get("type") == "Text":
                    count += 1
                    self.assertEqual(entry["handle remapping"]["map"], [{"key": "Data", "value": "Parameter 0"}], (tab, entry["componentData"]["name"]))
        self.assertGreater(count, 50)

    def test_data_wheel_follows_the_touched_dial(self):
        """Every control is a focus stop with one visible ring: the dials, the lists and the buttons. On Key 61 a dial whose inner knob had the focus flag left
        the wheel on the last dropdown, so turning it after a dial touch changed the phase taps; and a button without a stop left it on a hidden dial."""
        definitions, editors = self.definitions, set()
        bank = {"version": 1, "onAction": "Mouse Down", "handler": "Q-Link", "handleName": "QBank", "additionalData": ""}
        for tab, screen in self.raw.items():
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                kind = item["componentData"]["type"]
                stop = kind.startswith(("rotaryDial_", "eqDropdown_", "focusGroup_", "focusButton_"))
                # A touch on a band button keeps the wheel where it is; the row is a stop for the cursor.
                self.assertEqual(kind == "Button", bool(re.fullmatch(r"band \d+ touch", item["componentData"]["name"])), (tab, item["componentData"]["name"], "takes no focus"))
                self.assertEqual(item["bounds"]["acceptsHWFocus"], "Yes" if stop else "Children" if kind == "qLinkFrameOff" else "No", (tab, item["componentData"]["name"]))
                if stop:
                    self.assertEqual({c["bounds"]["acceptsHWFocus"] for c in definitions[kind]["componentsData"]}, {"No"}, kind)
                if not stop:
                    continue
                top = gen.CAPTION if kind.endswith(gen.CAPTIONED) else 0
                width, height = map(int, item["bounds"]["bounds"].split()[2:])
                rings = [c for c in definitions[kind]["componentsData"] if c["componentData"]["type"] == "Focus"]
                self.assertEqual([(c["bounds"]["whenVisible"], c["bounds"]["bounds"]) for c in rings], [("WhenFocussed", f"0 {top} {width} {height - top}")], kind)
                *actions, last = definitions[kind]["actions"]
                self.assertEqual(last, bank, kind)
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                if kind.startswith("focus"):
                    # The ring takes the touches while it shows: the faces stand below it, one transparent button per face above it.
                    children = definitions[kind]["componentsData"]
                    if kind.startswith("focusGroup_selected_band"):
                        touch = [c for c in screen["tui"]["componentDefinition"]["componentsData"] if c["componentData"]["type"] == "Button"]
                        self.assertEqual([c["componentData"]["name"] + " touch" for c in children[:-1]], [c["componentData"]["name"] for c in touch], kind)
                        for face, hit in zip(children, touch):
                            left, y = map(int, item["bounds"]["bounds"].split()[:2])
                            fx, fy, *size = map(int, face["bounds"]["bounds"].split())
                            self.assertEqual([left + fx, y + fy, *size], list(map(int, hit["bounds"]["bounds"].split())), kind)
                            self.assertEqual((hit["componentData"]["data"]["handleName"], hit["componentData"]["data"]["buttonId"]), (mapping["Data"], face["componentData"]["data"]["buttonId"]))
                        children = children + children[:-1]
                    count = len(children) // 2
                    self.assertEqual([c["componentData"]["type"] for c in children], ["Button"] * count + ["Focus"] + ["Button"] * count, kind)
                    for face, hit in zip(children[:count], children[count + 1:]):
                        self.assertEqual(face["bounds"], hit["bounds"], kind)
                        for key in ("handleName", "buttonId", "numButtonsInGroup"):
                            self.assertEqual(face["componentData"]["data"][key], hit["componentData"]["data"][key], kind)
                    presses = [(a["onAction"], a["handler"], mapping[a["handleName"]]) for a in actions]
                    target = handle_text(mapping.get("Touch", mapping["Data"]))
                    self.assertEqual(presses, [] if kind.startswith("focusGroup_") else [("Enter Pressed", "Toggle Switch", target if "Touch" in mapping else mapping["Data"])], kind)
                    if "Touch" in mapping:   # a momentary button: the wheel must not press it
                        self.assertEqual((mapping["Touch"], mapping["Data"]), (f"ResetOnGestureEnd/{target}", f"FromGesture/{target}"), kind)
                if kind.startswith("rotaryDial_"):
                    self.assertEqual([(a["onAction"], a["handler"], a["handleName"]) for a in actions],
                                     [("Double Click", "Show Overlay", "Data"), ("Enter Pressed", "Show Overlay", "Data")])
                    editors.update((a["additionalData"], kind.split("_")[1]) for a in actions)
        self.assertEqual(editors, {("eq value editor", "uni"), ("eq value editor bipolar", "bi")})
        text = gen.dump(self.files["tui-common.json"])
        for name, polarity in (("eq value editor", "Unipolar"), ("eq value editor bipolar", "Bipolar")):
            [overlay] = definitions[name]["componentsData"]
            self.assertEqual((overlay["componentData"]["type"], overlay["componentData"]["data"]["polarityType"]), ("KnobOverlay", polarity))
            self.assertEqual(overlay["bounds"]["acceptsHWFocus"], "Yes")
        # Both "version" keys of the overlay widget reach the file.
        self.assertEqual(len(re.findall(r'"type": "KnobOverlay",\s+"data": \{\s+"version": 2,\s+"version": 1,', text)), 2)

    def test_display_only_host_values_are_passive(self):
        fields = (gen.ADAPTER / "include/SDKAdapter/AdvancedHostFields.def").read_text()
        display_only = {self.host.index[ident] for ident in
                        re.findall(r"^ADV_PARAM\([^,]+,[^,]+,\"([^\"]+)\".*'D'\)$", fields, re.M)}
        self.assertTrue(display_only)
        seen = set()
        for screen in self.tabs().values():
            for entry in screen["tui"]["componentDefinition"]["componentsData"]:
                targets = display_only.intersection(handles(entry))
                if targets:
                    self.assertEqual(entry["componentData"]["type"], "Label", targets)
                    self.assertEqual(entry["bounds"]["acceptsHWFocus"], "No", targets)
                    seen.update(targets)
        self.assertEqual(seen, display_only)

    def test_band_panel_has_one_control_per_value(self):
        """The band controls stand once, on the selected-band handles. A copy for each of the 24 bands made the MPC stop the audio when it closed the page."""
        flat_tilt = gen.binding_names(r"types").index("FlatTilt")
        for tab in ("EQ", "STEREO"):
            parts = self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
            for caption, key in (("Freq", "frequencyHz"), ("Gain", "gainDb"), ("Q", "q"), ("Tilt Slope", "flatTiltSlope")):
                for kind in ("dial", "value"):
                    found = [c for c in parts if c["componentData"]["name"].startswith(f"{caption} {kind}")]
                    self.assertEqual(len(found), 1, (tab, caption, kind))
                    self.assertIn(self.host.index[f"selected_{key}"], handles(found[0]))
                    shown = {"Q": set(range(flat_tilt)), "Tilt Slope": {flat_tilt}}.get(caption)
                    if shown:
                        self.assertEqual(visibility(found[0])[self.host.selected("filterType")], shown)
            numbered = {self.host.index[f"b{band}_{key}"] for band in range(1, gen.CHIP_BANDS + 1) for key in ("filterType", "frequencyHz", "gainDb", "q", "flatTiltSlope")}
            self.assertFalse(numbered & {h for c in parts for h in handles(c)}, tab)
        replacements = {e["key"]: e["value"] for e in self.files["tui-common.json"]["pageData"]["replacementStrings"]}
        self.assertEqual(replacements[self.host.selected("band")], [str(band) for band in range(1, gen.CHIP_BANDS + 1)])

    def test_tab_and_text_label_shape(self):
        # SDK docs/ui-reference.md 3.5 (qlinkBoundsData is required, key order) and 6.x Label (handleName present: "Data" or "Invalid"):
        # a missing or empty required key makes the host drop the whole TUI.json (blank screen on the Key 61).
        for tab, screen in self.tabs().items():
            self.assertEqual(list(screen["tui"]), ["version", "tabName", "componentDefinition", "qlinkBoundsData"], tab)
        def walk(value):
            if isinstance(value, dict):
                if value.get("type") == "Text" and "textStyle" in value:
                    self.assertIn(value.get("handleName"), ("Data", "Invalid"))
                for v in value.values():
                    walk(v)
            elif isinstance(value, list):
                for v in value:
                    walk(v)
        walk(self.files)

    def test_eq_delay_is_a_readout(self):
        """The delay is no control: a small dim value with the word behind it, under the settings state at the right end of every toolbar."""
        for tab, screen in self.tabs().items():
            parts = {c["componentData"]["name"]: c for c in screen["tui"]["componentDefinition"]["componentsData"]}
            state, value, word = [list(map(int, parts[name]["bounds"]["bounds"].split())) for name in ("settings state", "latency ms", "delay")]
            self.assertEqual({parts[name]["componentData"]["type"] for name in ("settings state", "latency ms", "delay")}, {"Label"}, tab)
            self.assertLessEqual(state[1] + state[3], value[1], tab)
            self.assertLessEqual(value[0] + value[2], word[0], tab)
            self.assertEqual({state[0] + state[2], word[0] + word[2]}, {gen.RIGHT}, tab)

    def test_new_controls_are_bound(self):
        """Every action / extra parameter appended after index 366 has its native control in the right tab (EQ toolbar and strip, Dynamic options, Stereo mono)."""
        wanted = {"EQ": ["act_undo", "act_redo", "ab_slot", "act_ab_copy", "split_mode", "act_band_split", "selected_solo",
                         "act_band_duplicate", "act_band_add", "act_band_delete", "selected_cutSlopeFine", "selected_cutMode", "phase_mode", "phase_quality",
                         "adv_state", "adv_latency_ms", "view_range", "view_zoom", "act_zoom_in", "act_zoom_out", "view_piano", "view_scale_root", "view_scale", "view_list_1", "view_sketch", "view_fullscreen", "view_multi",
                         "view_spectrum", "view_keys", "chip_page", "act_chip_prev", "act_chip_next"],
                  "DYNAMIC": ["selected_dynamic_mode", "selected_dynamic_detector", "selected_dynamic_trigger", "selected_dynamic_autoTiming",
                              "selected_dynamic_autoThreshold", "selected_dynamic_hpf", "selected_dynamic_lpf", "sidechain_listen", "spectral_enabled", "spectral_fft",
                              "spectral_thresholdDb", "spectral_rangeDb", "spectral_density", "spectral_tilt", "spectral_attackMs", "spectral_releaseMs",
                              "spectral_autoTiming", "spectral_autoThreshold", "spectral_autoRange", "spectral_stereoLink", "spectral_lowHz", "spectral_highHz", "spectral_delta", "adv_state"],
                  "ANALYZER": ["analyzer_rta_weighting", "analyzer_rta_average", "analyzer_compare"],
                  "STEREO": ["stereo_mono", "stereo_monitor", "stereo_link"],
                  "OUTPUT": ["out_gainScale", "out_autoGain", "out_autoGainMode", "out_autoGainCapture", "out_autoGainDb", "phase_mode", "phase_quality",
                             "out_character", "out_oversampling", "out_dither", "adv_state", "adv_latency", "adv_latency_ms", "adv_latency_phase",
                             "adv_latency_spectral", "adv_latency_character", "adv_latency_other"]}
        for tab, idents in wanted.items():
            bound = set(handles(self.tabs()[tab]["tui"]))
            for ident in idents:
                self.assertGreaterEqual(self.host.index[ident], 367, ident)
                self.assertIn(self.host.index[ident], bound, f"{tab}: {ident} has no control")

    def test_every_new_host_id_is_drawn(self):
        """Every id of AdvancedHostFields.def (except the per-slot backing values, reached through the selected_ aliases) has a control on some page."""
        bound = set()
        for screen in self.tabs().values():
            bound |= set(handles(screen["tui"]))
        for line in gen.ADVANCED_DEF.read_text().splitlines():
            if line.startswith(("ADV_PARAM(", "ADV_SLOT(")):
                ident = re.findall(r"\"([^\"]*)\"", line)[0]
                self.assertIn(self.host.index[ident], bound, f"{ident} has no control")

    def test_control_ownership(self):
        def bound(tab, key):
            parts = self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
            return [item for item in parts if self.host.index[key] in handles(item)]

        self.assertEqual([x["componentData"]["name"] for x in bound("STEREO", "STEREO_balance")], ["Balance value", "Balance dial"])
        self.assertEqual(bound("OUTPUT", "STEREO_balance"), [])
        for tab in gen.TABS:
            self.assertEqual([x["componentData"]["name"] for x in bound(tab, "OUTPUT_bypass")], ["power"], tab)
        pair = bound("STEREO", "stereo_link")
        self.assertEqual([x["componentData"]["data"]["buttonId"] for x in pair], [0, 1])
        self.assertTrue(all(x["componentData"]["data"]["numButtonsInGroup"] == 2 for x in pair))
        multi = bound("EQ", "view_multi")
        self.assertEqual(len(multi), 2)
        for fullscreen in (0, 1):
            gate = f"IndexedEnabling/{fullscreen}/2/{self.host.p('view_fullscreen')}"
            active = [x for x in multi if gate in x["bounds"]["additionalInvalidatingHandles"]]
            self.assertEqual(len(active), 1)
            self.assertEqual(f"IndexedEnabling/1/2/{self.host.p('view_toolbar')}" in
                             active[0]["bounds"]["additionalInvalidatingHandles"], bool(fullscreen))

    def test_repeated_controls_are_the_same_parameter(self):
        """A control that several tabs repeat sets one parameter everywhere, and the value beside a dial belongs to the parameter the dial turns."""
        repeated = {"power": "OUTPUT_bypass", "settings state": "adv_state", "latency ms": "adv_latency_ms", "band power": "selected_enabled", "solo": "selected_solo",
                    "duplicate": "act_band_duplicate", "split": "act_band_split", "phase mode": "phase_mode", "phase quality": "phase_quality", "add band": "act_band_add", "delete band": "act_band_delete",
                    "bands previous": "act_chip_prev", "bands next": "act_chip_next", **{f"band {n}": "selected_band" for n in range(1, gen.CHIP_BANDS + 1)}}
        seen, slots = {}, {self.host.selected(key) for key in ("band", "frequencyHz", "gainDb", "q", "flatTiltSlope")}
        selector = self.host.selected("band")
        for tab, screen in self.tabs().items():
            values = {}
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                name, kind, data = (item["componentData"][key] for key in ("name", "type", "data"))
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                handle = mapping.get(data.get("handleName"), data.get("handleName"))
                where = tuple(item["bounds"].get("additionalInvalidatingHandles", []))
                if name in repeated:
                    self.assertEqual(handle.split("/")[-1], self.host.p(repeated[name]), (tab, name))
                    seen.setdefault(name, set()).add(tab)
                elif not (kind.startswith("nativePanel") or data.get("type") == "Text" or "/" in handle_text(handle)):
                    seen.setdefault((name, handle), set()).add(tab)
                if name.endswith(" value") and not kind.startswith("rotaryDial_"):
                    values[name[:-6], where] = handle
                if name.endswith(" dial") and handle != selector:   # the value of the Band dial is its number
                    self.assertEqual(values[name[:-5], where], handle, (tab, name))
        for name in repeated:
            self.assertGreaterEqual(len(seen[name]), 2, f"{name} is not repeated: drop it from the table")
        owners = {}
        for key, tabs in seen.items():
            if isinstance(key, tuple) and key[1]:
                owners.setdefault(key[1], {}).setdefault(key[0], set()).update(tabs)
        # Any other parameter with controls on two tabs is named here, so that a new repetition is a decision.
        across = {handle for handle, names in owners.items() if len(set().union(*names.values())) > 1}
        allowed = {self.host.p(k) for k in ("selected_band", "selected_placement", "split_mode", "overlay_instance", "adv_latency_ms")}
        allowed |= slots | {self.host.selected("filterType")}   # the band dials on EQ and STEREO, the band readout on DYNAMIC
        allowed |= {self.host.p(f"b{n}_enabled") for n in range(1, gen.CHIP_BANDS + 1)}
        self.assertLessEqual(across, allowed)

    def views(self, tab):
        """Every state of a tab that shows other parts: the page views, fullscreen, the analyzer modes, the filter types and the chip pages."""
        return [{self.host.p(ident): step for ident, step in state.items()} for state in self.states(tab)]

    @staticmethod
    def states(tab):
        types = [{"selected_filterType": i} for i in (0, 3, 9)]
        return {"EQ": [{**a, **b, **c, **d} for a in types for b in ({}, {"view_toolbar": 1}) for c in ({}, {"view_fullscreen": 1}, {"chip_page": 1}) for d in ({}, {"view_zoom": 2})],
                "DYNAMIC": [{}, {"view_dynamic": 1}], "STEREO": [{}, *({"view_stereo": 1, **a} for a in types)], "OUTPUT": [{}, {"view_output": 1}],
                "ANALYZER": [{"analyzer_mode": i} for i in range(7)]}[tab]

    def test_one_spacing_scale(self):
        """Nothing touches: the page edge, the blocks and the panel edges keep EDGE, and neighbours stand 4, 8, 12 or at least 24 px apart (design.md)."""
        left_edge, right_edge, bottom_edge = gen.EDGE, gen.RIGHT, gen.HEIGHT - gen.EDGE
        for tab, screen in self.tabs().items():
            region = self.pages[tab]["region"]
            self.assertEqual((region[0], region[1] - 110, region[2]), (gen.EDGE, gen.TOP + gen.CONTROL + gen.EDGE, gen.RIGHT - gen.EDGE), tab)
            below = gen.CHIPS_Y if tab in ("EQ", "DYNAMIC") else gen.PANEL_Y
            self.assertEqual(region[1] - 110 + region[3] + gen.EDGE, below, tab)
            for view in self.views(tab):
                renderer = preview.Renderer(ROOT / "skin", MPCKIT, view)
                panels, boxes = {}, []
                for item in screen["tui"]["componentDefinition"]["componentsData"]:
                    info = item["componentData"]
                    name, kind = info["name"], info["type"]
                    if not renderer.enabled(item["bounds"]) or name.startswith(("Analyzer marker", "Fullscreen marker", "Overlay Instance")):
                        continue
                    x, y, w, h = map(int, item["bounds"]["bounds"].split())
                    if kind == "nativePanelFill":
                        continue   # one pixel inside its keyline
                    if kind == "nativePanelKeyline":
                        panels[x, y, w, h] = name
                    elif kind != "Image" and not name.endswith(" value") and "selected " not in name and " value band" not in name and "band number" not in name:
                        boxes.append((name, x, y, x + w, y + h, kind))
                self.assertTrue(boxes)
                for name, x0, y0, x1, y1, _ in boxes:
                    self.assertTrue(left_edge <= x0 and x1 <= right_edge and gen.TOP <= y0 and y1 <= bottom_edge, (tab, view, name))
                    inside = [(px, py, px + pw, py + ph) for px, py, pw, ph in panels if px < x1 and x0 < px + pw and py < y1 and y0 < py + ph]
                    for px0, py0, px1, py1 in inside:
                        self.assertTrue(px0 + gen.EDGE <= x0 and x1 <= px1 - gen.EDGE and py0 + gen.EDGE <= y0 and y1 <= py1 - gen.EDGE, (tab, view, name, "touches the panel edge"))
                for a, b in itertools.permutations(boxes, 2):
                    if a[2] < b[4] and b[2] < a[4] and a[3] <= b[1]:   # b stands right of a
                        gap = b[1] - a[3]
                        joined = gap == 0 and (a[5].startswith("rotaryDial_") and b[5].startswith("rotaryDial_") or a[4] - a[2] == gen.CAPTION == b[4] - b[2]
                                               or {a[0], b[0]} <= {"undo", "redo", "slot A", "slot B", "copy ab", "spectrum", "keyboard", "zoom in", "zoom out"})
                        dial_captions = a[4] - a[2] == gen.CAPTION or b[4] - b[2] == gen.CAPTION or gap == 0 and "..." in a[0] + b[0] or {a[0], b[0]} & {"more bands"}
                        self.assertTrue(joined or dial_captions or gap in (4, 8, 12) or gap >= 24, (tab, view, a[0], b[0], gap))
                    if a[1] < b[3] and b[1] < a[3] and a[4] <= b[2]:   # b stands below a
                        gap = b[2] - a[4]
                        self.assertTrue(gap in (0, 8, 12) or gap >= 24, (tab, view, a[0], b[0], gap))
                        if gap == 0:
                            self.assertTrue(a[4] - a[2] == gen.CAPTION or a[0] == "settings state", (tab, view, a[0], b[0], "touch"))

    def test_buttons_share_one_height(self):
        for tab, screen in self.tabs().items():
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                name, kind = item["componentData"]["name"], item["componentData"]["type"]
                if kind.startswith(("Button", "eqDropdown_")):
                    height = int(item["bounds"]["bounds"].split()[3])
                    self.assertEqual(height, gen.CHIP_HEIGHT if re.fullmatch(r"band \d+", name) else gen.CONTROL, (tab, name))

    def test_stereo_per_band_view_has_the_band_dials(self):
        """The same dials as on EQ."""
        parts = {c["componentData"]["name"]: c for c in self.tabs()["STEREO"]["tui"]["componentDefinition"]["componentsData"]}
        self.assertIn(self.host.index["selected_band"], handles(parts["Band dial"]))
        for caption, key in (("Freq", "frequencyHz"), ("Gain", "gainDb"), ("Q", "q"), ("Tilt Slope", "flatTiltSlope")):
            for part in ("dial", "value"):
                self.assertIn(self.host.index[f"selected_{key}"], handles(parts[f"{caption} {part}"]))

    def test_page_views_are_complete(self):
        """Each view parameter has its switch on its tab only, and parts for both of its steps."""
        for tab, ident in (("EQ", "view_toolbar"), ("DYNAMIC", "view_dynamic"), ("STEREO", "view_stereo"), ("OUTPUT", "view_output")):
            handle = self.host.p(ident)
            for other, screen in self.tabs().items():
                parts = screen["tui"]["componentDefinition"]["componentsData"]
                switch = [c for c in parts if c["componentData"]["data"].get("handleName") == handle]
                conditional = {h for c in parts for h in c["bounds"].get("additionalInvalidatingHandles", [])}
                self.assertEqual(bool(switch), other == tab, (other, ident))
                for step in range(2):
                    self.assertEqual(f"IndexedEnabling/{step}/2/{handle}" in conditional, other == tab, (other, ident, step))

    def controls(self, tab, view):
        """[(id of the parameter, stop)] of the shown stops of a tab."""
        renderer = preview.Renderer(ROOT / "skin", MPCKIT, view)
        shown = []
        for item in self.raw[tab]["tui"]["componentDefinition"]["componentsData"]:
            if item["bounds"]["acceptsHWFocus"] == "Yes" and renderer.enabled(item["bounds"]):
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                handle = mapping["Data"]
                shown.append((self.host.names[int(handle.rpartition("Parameter ")[2])], item))
        return shown

    def test_qlinks_turn_what_stands_in_their_bank(self):
        """In every view a knob's control is visible in the area of its bank, the knobs of a bank follow the controls from the left (a column from its top), and
        every shown dial, list and choice has a knob. The places that are left hold visible switches of the page: no knob is empty while one has none."""
        without = {"ab_slot", "view_dynamic"}   # no settings of the sound, and every knob of their pages is taken
        for tab in gen.TABS:
            targets, areas = gen.qlink_targets(self.host, tab), self.raw[tab]["tui"]["qlinkBoundsData"]
            self.assertEqual(areas, ["%d %d %d %d" % area for area in gen.QLINK_AREAS[tab]])
            self.assertEqual(self.raw[tab]["qlinks"]["Q-Links"],
                             {f"Q-Link {n}": self.host.index[f"q_{tab.lower()}_{n}"] if n in targets else -1 for n in range(1, 17)})
            for state in self.states(tab):
                view = {self.host.p(ident): step for ident, step in state.items()}
                shown, reached, last = self.controls(tab, view), set(), {}
                for knob, rows in targets.items():
                    ident = next((row[0] for row in rows if row[1] is None or row[2] <= state.get(row[1], 0) <= row[3]), None)
                    if ident is None:
                        continue
                    if state.get("view_fullscreen") and knob <= 12:   # the panel is hidden, its knobs go on working
                        continue
                    places = [item for name, item in shown if name == ident]
                    if ident in gen.QLINK_GUESTS and (ident != "selected_band" or tab == "DYNAMIC"):
                        self.assertTrue(places or ident in ("view_pan", "selected_band"), (tab, state, knob, ident, "not shown"))   # the graph; a value in the toolbar
                        reached.add(ident)
                        continue
                    ax, ay, aw, ah = gen.QLINK_AREAS[tab][(knob - 1) // 4]
                    bounds = [tuple(map(int, item["bounds"]["bounds"].split())) for item in places]
                    inside = [(x, y) for x, y, w, h in bounds if ax <= x and x + w <= ax + aw and ay <= y and y + h <= ay + ah]
                    self.assertEqual(len(inside), 1, (tab, state, knob, ident))
                    self.assertGreater(inside[0], last.get((knob - 1) // 4, (-1, -1)), (tab, state, knob, ident, "out of order"))
                    last[(knob - 1) // 4] = inside[0]
                    reached.add(ident)
                if state.get("view_fullscreen"):
                    continue
                adjustable = {name for name, item in shown if not item["componentData"]["type"].startswith("focusButton_")}
                self.assertLessEqual(adjustable - reached, without, (tab, state))
                momentary = {"act_undo", "act_redo", "act_ab_copy", "act_zoom_in", "act_zoom_out", "act_view_fit", "act_chip_prev", "act_chip_next", "act_band_add",
                             "act_band_delete", "act_band_duplicate", "act_band_split", "match_generate", "match_apply", "match_clear"}
                empty = [knob for knob in range(1, 17) if not any(row[1] is None or row[2] <= state.get(row[1], 0) <= row[3] for row in targets.get(knob, []))]
                if empty:
                    self.assertFalse({name for name, _ in shown} - reached - momentary, (tab, state, empty, "a knob is empty"))

    def test_bank_areas_are_clear(self):
        """The host's frame and its Q mark cover no control, and the frame stays off the overlay page with its markers."""
        font = preview.Renderer(ROOT / "skin", MPCKIT).font
        covered = []
        for tab in gen.TABS:
            region = self.pages[tab]["region"]
            for i, (x, y, w, h) in enumerate(gen.QLINK_AREAS[tab]):
                self.assertTrue(0 <= x and x + w <= gen.WIDTH and 0 <= y and y + h <= gen.HEIGHT, (tab, i))
                self.assertTrue(y >= region[1] - 110 + region[3] or y + h <= region[1] - 110, (tab, i, "crosses the overlay"))
                for ox, oy, ow, oh in gen.QLINK_AREAS[tab][:i]:
                    self.assertTrue(x >= ox + ow or ox >= x + w or y >= oy + oh or oy >= y + h, (tab, i, "areas overlap"))
                for item in self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]:
                    kind, (ix, iy, iw, ih) = item["componentData"]["type"], map(int, item["bounds"]["bounds"].split())
                    if kind.startswith(("nativePanel", "Image")):
                        continue
                    style = item["componentData"]["data"].get("textStyle", {})
                    if kind == "Label" and item["componentData"]["data"].get("text"):   # what counts is the text, not its box
                        length, height = font(style["font"]["height"]).getlength(item["componentData"]["data"]["text"]), float(style["font"]["height"]) / 1.51
                        ix += round((iw - length) / 2) if "horizontallyCentred" in style["justification"] else 5   # the host's label has a border of 5 px
                        iw, iy, ih = round(length), round(iy + (ih - height) / 2), round(height)
                    elif kind.startswith("rotaryDial_") or kind.endswith(gen.CAPTIONED):   # the caption is a label of its own
                        iy, ih = iy + gen.CAPTION, ih - gen.CAPTION
                    wide, high = min(x + gen.Q_MARK, ix + iw) - max(x, ix), min(y + gen.Q_MARK, iy + ih) - max(y, iy)
                    if min(wide, high) > 0:
                        covered.append(f"{tab} bank {i + 1}: {item['componentData']['name']} {wide} x {high} px")
        self.assertFalse(covered, "\n".join(["", *covered]))

    def test_cursor_starts_at_the_top_left(self):
        """The host walks the stops row by row. The first one is the plug-in's power button, and no two tops are so near that the row is in doubt."""
        for tab in gen.TABS:
            for view in self.views(tab):
                stops = [(*map(int, item["bounds"]["bounds"].split()[:2]), item["componentData"]["name"]) for _, item in self.controls(tab, view)]
                self.assertEqual(min(stops, key=lambda s: (s[1], s[0])), (gen.EDGE, gen.TOP, "power"), (tab, view))
                tops = sorted({y for _, y, _ in stops})
                for upper, lower in itertools.pairwise(tops) if hasattr(itertools, "pairwise") else zip(tops, tops[1:]):
                    self.assertTrue(lower - upper <= 4 or lower - upper >= 48, (tab, view, upper, lower))
                for row in preview.cursor_rows(stops):
                    self.assertEqual(len({x for x, _, _ in row}), len(row), (tab, view, row))

    def test_frame_is_off_over_fullscreen(self):
        for tab, screen in self.raw.items():
            gates = [item["bounds"]["additionalInvalidatingHandles"] for item in screen["tui"]["componentDefinition"]["componentsData"] if item["componentData"]["type"] == "qLinkFrameOff"]
            self.assertEqual(gates, [[f"IndexedEnabling/1/2/{self.host.p('view_fullscreen')}"]] if tab == "EQ" else [], tab)
        self.assertEqual((self.definitions["qLinkFrameOff"]["version"], self.definitions["qLinkFrameOff"]["hideQLinkBounds"]), (4, True))
        x, y, w, h = self.pages["EQ FULL"]["region"]   # the host may keep a frame until the focus moves: the graph covers it
        for bx, by, bw, bh in gen.QLINK_AREAS["EQ"][:3]:
            self.assertTrue(x <= bx and bx + bw <= x + w and y <= by + 110 and by + 110 + bh <= y + h, (bx, by, bw, bh))

    def test_overlay_instance_handle(self):
        for tab, screen in self.tabs().items():
            parts = {c["componentData"]["name"]: c for c in screen["tui"]["componentDefinition"]["componentsData"]}
            strip = parts["Overlay Instance"]["componentData"]["data"]
            self.assertEqual(strip["handleName"], f"Parameter {self.host.index['overlay_instance']}", tab)
            self.assertEqual((strip["numFrames"], strip["imageType"]), (33, "FilmStrip"))

    def test_band_bars(self):
        eq = self.tabs()["EQ"]["tui"]["componentDefinition"]["componentsData"]
        bars = [c["componentData"]["data"]["handleName"] for c in eq if c["componentData"]["name"].endswith(" enabled")]
        wanted = [f"Parameter {self.host.index[f'b{i}_enabled']}" for i in range(1, 25)]
        self.assertEqual(sorted(set(bars)), sorted(wanted))   # two chip pages of 19 chips: bands 1 - 18 and 24, band 1 and 7 - 24
        self.assertEqual(len(bars), 36)
        for tab in ("EQ", "DYNAMIC"):
            parts = self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
            for band in (1, 24):
                for suffix in ("", " enabled"):
                    shared = [c for c in parts if c["componentData"]["name"] == f"band {band}{suffix}"]
                    self.assertEqual(len(shared), 1)
                    gates = shared[0]["bounds"].get("additionalInvalidatingHandles", [])
                    expected = [f"IndexedEnabling/0/2/{self.host.p('view_fullscreen')}"] if tab == "EQ" else []
                    self.assertEqual(gates, expected)

    def test_markers_and_instance_unchanged(self):
        from PIL import Image
        for number, tab in enumerate(gen.TABS, 1):
            screen = self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
            parts = {c["componentData"]["name"]: c for c in screen}
            page = self.pages[tab]
            for key, label in (("left", "Analyzer marker left"), ("right", "Analyzer marker right")):
                rect, rgb = page[key]
                self.assertEqual(parts[label]["bounds"]["bounds"], f"{rect[0]} {rect[1] - 110} {rect[2]} {rect[3]}")
                picture = ROOT / "skin/resources" / parts[label]["componentData"]["data"]["image"]
                self.assertEqual(Image.open(picture).convert("RGB").getpixel((3, 3)), (rgb >> 16, rgb >> 8 & 255, rgb & 255))
            rect = page["instance"]
            self.assertEqual(parts["Overlay Instance"]["bounds"]["bounds"], f"{rect[0]} {rect[1] - 110} {rect[2]} {rect[3]}")
            if tab == "EQ":
                full = self.pages["EQ FULL"]
                for key, label in (("left", "Fullscreen marker left"), ("right", "Fullscreen marker right")):
                    rect, rgb = full[key]
                    self.assertEqual(parts[label]["bounds"]["bounds"], f"{rect[0]} {rect[1] - 110} {rect[2]} {rect[3]}")
                    picture = ROOT / "skin/resources" / parts[label]["componentData"]["data"]["image"]
                    self.assertEqual(Image.open(picture).convert("RGB").getpixel((3, 3)), (rgb >> 16, rgb >> 8 & 255, rgb & 255))
                fs = f"Parameter {self.host.index['view_fullscreen']}"
                self.assertIn(f"IndexedEnabling/1/2/{fs}", parts["Fullscreen marker left"]["bounds"]["additionalInvalidatingHandles"])
                self.assertIn(f"IndexedEnabling/0/2/{fs}", parts["Analyzer marker left"]["bounds"]["additionalInvalidatingHandles"])
        with Image.open(ROOT / "skin/resources/eq_overlay_instance.png") as strip:
            self.assertEqual(strip.size, (6, 198))

    def test_page_controls_and_labels_do_not_overlap(self):
        for tab, screen in self.tabs().items():
            cells = []
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                info = item["componentData"]
                # Artwork and panel backgrounds layer intentionally.
                if info["type"].startswith("nativePanel") or info["type"] == "Image":
                    continue
                x, y, w, h = map(int, item["bounds"]["bounds"].split())
                cells.append((info["name"], visibility(item), x, y, x+w, y+h))
            for a, b in itertools.combinations(cells, 2):
                if a[4] <= b[2] or b[4] <= a[2] or a[5] <= b[3] or b[5] <= a[3] or dial_text((a[0], a[2:]), (b[0], b[2:])):
                    continue
                self.assertTrue(any(a[1][k].isdisjoint(b[1][k]) for k in a[1].keys() & b[1].keys()),
                                (tab, a, b))

    def test_unique_active_bindings(self):
        """One editing surface per parameter and radio step in each reachable view."""
        for tab, screen in self.tabs().items():
            bindings = {}
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                info = item["componentData"]
                if not info["type"].startswith(("Button", "rotaryDial_", "eqDropdown_")):
                    continue
                data = info["data"]
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                handle = mapping.get(data["handleName"], data["handleName"])
                handle = re.sub(r"^(?:Invert/|ResetOnGestureEnd/)+", "", handle)
                key = (handle, data["buttonId"] if data.get("numButtonsInGroup", 1) > 1 else None)
                gates = visibility(item)
                for other, previous in bindings.setdefault(key, []):
                    self.assertTrue(any(gates[k].isdisjoint(previous[k]) for k in gates.keys() & previous.keys()),
                                    (tab, key, other, info["name"]))
                bindings[key].append((info["name"], gates))

    def test_shared_controls(self):
        def parts(tab):
            return self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
        for name in ("phase mode", "phase quality", "PHASE", "LINEAR QUALITY"):   # the same captioned lists on both tabs
            on_eq, on_output = (next(i for i in parts(tab) if i["componentData"]["name"] == name) for tab in ("EQ", "OUTPUT"))
            self.assertEqual(on_eq["bounds"]["bounds"].split()[1:], on_output["bounds"]["bounds"].split()[1:])
        more = [i["componentData"]["data"] for i in parts("EQ")
                if i["componentData"]["data"].get("handleName") == self.host.p("view_toolbar")]
        self.assertEqual([d["numButtonsInGroup"] for d in more], [1])
        self.assertEqual(sum(self.host.index["selected_dynamic_enabled"] in handles(i)
                             for i in parts("DYNAMIC")), 1)  # one power button
        names = [i["componentData"]["name"] for i in parts("ANALYZER")]
        for name, count in (("fft size", 2), ("window", 2), ("Range dial", 2),
                            ("Smoothing dial", 2), ("Speed dial", 1)):
            self.assertEqual(names.count(name), count, name)

    def test_match_recording_outlasts_the_touch(self):
        """The host writes a ResetOnGestureEnd button only when the finger lifts, so the two capture buttons must keep their state."""
        text = json.dumps(self.files)
        for key in ("match_capture_source", "match_capture_reference"):
            handle = self.host.p(key)
            self.assertIn(f'"{handle}"', text, key)
            self.assertNotIn(f'ResetOnGestureEnd/{handle}"', text, key)

    def test_analyzer_exposes_only_active_controls(self):
        parts = self.tabs()["ANALYZER"]["tui"]["componentDefinition"]["componentsData"]
        expected = {
            "Spectrum": "freeze hold fft_size window source compare smoothing range tilt",
            "RTA": "freeze fft_size window rta_resolution rta_weighting range rta_average",
            "Spectrogram": "freeze fft_size window palette range smoothing speed",
            "Waterfall": "freeze fft_size window range smoothing speed decay angle",
            "Goniometer": "freeze",
            "Stereo Frequency": "freeze fft_size window range",
            "Waveform": "freeze",
        }
        choices = {r["key"]: r["value"] for r in self.files["tui-common.json"]["pageData"]["replacementStrings"]}
        self.assertEqual(choices[self.host.p("analyzer_rta_resolution")], list("123456"))
        mode_handle = self.host.p("analyzer_mode")
        names = {self.host.p(k): k for k in self.host.index if k.startswith("analyzer_")}
        self.assertEqual(set(choices[mode_handle]), set(expected))
        for mode, name in enumerate(choices[mode_handle]):
            renderer = preview.Renderer(ROOT / "skin", MPCKIT, {mode_handle: mode})
            shown, rects = [], []
            for item in parts:
                bounds, info = item["bounds"], item["componentData"]
                gates = bounds.get("additionalInvalidatingHandles", [])
                if not renderer.enabled(bounds):
                    continue
                x, y, w, h = map(int, bounds["bounds"].split())
                if gates:  # Hidden mode captions and dials must not overlap any visible controls.
                    here = (info["name"], (x, y, x+w, y+h))
                    for other in rects:
                        left, top, right, bottom = other[1]
                        self.assertTrue(x >= right or y >= bottom or x+w <= left or y+h <= top or dial_text(here, other), (name, info["name"]))
                    rects.append(here)
                if info["type"] == "Label":
                    continue
                data = info["data"].get("handleName")
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                target = mapping.get("Text", mapping.get(data, data))
                if target in names and target != mode_handle:
                    self.assertEqual(info["type"].startswith("eqDropdown_"), target in choices and names[target] not in self.host.flags, names[target])
                    shown.append(names[target])
            self.assertCountEqual(shown, ["analyzer_" + suffix for suffix in expected[name].split()], name)

    def test_lists_open_in_the_popup_of_the_host(self):
        """Every list field opens the MenuOverlay of its own list: bound to the gate (three steps), ten rows a page, one row key and one tick per choice."""
        data = self.files["tui-common.json"]["pageData"]
        choices = {r["key"]: r["value"] for r in data["replacementStrings"]}
        header, view = self.files["@header"], (gen.ADAPTER / "include/SDKAdapter/HostView.h").read_text()
        targets, counts = (list(map(int, re.search(rf"choiceList{name}\[\]=\{{([0-9,]+)\}}", header)[1].split(","))) for name in ("Targets", "Counts"))
        self.assertIn(f"choiceListCount={len(targets)};", header)
        self.assertIn(f"listSlots={gen.LIST_SLOTS},listRows={gen.LIST_ROWS},listPages={gen.LIST_PAGES};", view)
        self.assertEqual(len(set(targets)), len(targets))
        opened, page = set(), self.host.p("view_list_page")
        for tab, screen in self.tabs().items():
            for item in screen["tui"]["componentDefinition"]["componentsData"]:
                kind = item["componentData"]["type"]
                if not kind.startswith("eqDropdown_"):
                    continue
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                definition = self.definitions[kind]
                enter, *shows, bank = definition["actions"]
                self.assertEqual((enter["onAction"], enter["handler"], enter["handleName"]), ("Enter Pressed", "Toggle Switch", "Open"))
                self.assertEqual([(a["onAction"], a["handler"], a["handleName"]) for a in shows], [(t, "Show Overlay", "Data") for t in ("Mouse Down", "Enter Pressed")])
                self.assertEqual(bank["handler"], "Q-Link")
                [name] = {a["additionalData"] for a in shows}
                k = int(name.split()[-1])
                focus, button = definition["componentsData"][-2:]
                self.assertEqual((focus["componentData"]["type"], focus["bounds"]["whenVisible"]), ("Focus", "WhenFocussed"))
                tap = button["componentData"]["data"]
                self.assertEqual((tap["handleName"], tap["buttonId"], tap["numButtonsInGroup"], button["bounds"]["bounds"]), ("Open", 2, 3, focus["bounds"]["bounds"]))
                mapping.pop("QBank")
                self.assertEqual(mapping, {"Data": f"Parameter {targets[k - 1]}", "Open": self.host.p(f"view_list_{k}")}, (tab, kind))
                opened.add(k)
        self.assertEqual(opened, set(range(1, len(targets) + 1)))
        for k, (target, count) in enumerate(zip(targets, counts), 1):
            texts, gate = choices[f"Parameter {target}"], self.host.p(f"view_list_{k}")
            self.assertEqual((len(texts), choices[gate]), (count, ["-", "List", "-"]))
            overlay, panel, *parts = self.definitions[f"eq list {k}"]["componentsData"]
            self.assertEqual((overlay["componentData"]["type"], overlay["bounds"]["bounds"], overlay["handle remapping"]["map"]),
                             ("MenuOverlay", "0 0 1280 800", [{"key": "Data", "value": gate}]))
            self.assertEqual([(a["onAction"], a["handler"]) for a in overlay["componentData"]["data"]["actions"]], [("Focus Lost", "Focus Lost")])
            x, y, w, h = map(int, panel["bounds"]["bounds"].split())
            self.assertEqual((x, w), (0, 426))   # the closing tap lands right of it (MpcKit host_popup_close.h)
            pages = -(-count // gen.LIST_ROWS)
            for i, text in enumerate(texts):
                label, tick, row = parts[3 * i:3 * i + 3]
                own = {} if pages == 1 else {page: {i // gen.LIST_ROWS}}
                self.assertEqual((label["componentData"]["data"]["text"], visibility(label), visibility(row)), (text, own, own))
                self.assertEqual(visibility(tick), {f"Parameter {target}": {i}, **own})
                self.assertEqual(row["handle remapping"]["map"], [{"key": "Data", "value": "FromGesture/" + self.host.p(f"view_list_row_{i % gen.LIST_ROWS + 1}")}])
                rx, ry, rw, rh = map(int, row["bounds"]["bounds"].split())
                self.assertTrue(x <= rx and rx + rw <= x + w and y <= ry and ry + rh <= y + h and ry == 112 + 62 * (i % gen.LIST_ROWS), (k, i))
            turns = {c["componentData"]["name"]: visibility(c)[page] for c in parts[3 * count:]}
            self.assertEqual(turns, {} if pages == 1 else {"prev": set(range(1, pages)), "next": set(range(pages - 1))})

    def test_native_widgets_stay_out_of_the_overlay(self):
        hidden = f"IndexedEnabling/0/2/Parameter {self.host.index['view_fullscreen']}"
        for tab, screen in self.tabs().items():
            # the EQ tab has a second, larger overlay page while the graph is fullscreen: only the widgets that stay visible then (the toolbar) are checked against it
            regions = [(self.pages[tab]["region"], False)] + ([(self.pages["EQ FULL"]["region"], True)] if tab == "EQ" else [])
            for region, fullscreen in regions:
              ox0, oy0, ox1, oy1 = region[0], region[1] - 110, region[0] + region[2], region[1] - 110 + region[3]
              for c in screen["tui"]["componentDefinition"]["componentsData"]:
                name = c["componentData"]["name"]
                if name.startswith(("Analyzer marker", "Overlay Instance", "Fullscreen marker")):
                    continue
                if fullscreen and hidden in c["bounds"].get("additionalInvalidatingHandles", []):
                    continue
                x, y, w, h = (float(v) for v in c["bounds"]["bounds"].split())
                self.assertFalse(x < ox1 and x + w > ox0 and y < oy1 and y + h > oy0, f"{tab}: {name} overlaps the overlay rectangle")
                self.assertLessEqual(x + w, 1280)
                self.assertLessEqual(y + h, 628)


class Palette(unittest.TestCase):
    def test_palette_is_one_table(self):
        """BandPalette.def is the only colour table: the C++ overlay includes it (no second literal list), and every native chip colour bar has the colour of its slot."""
        from PIL import Image
        header = (gen.ADAPTER / "include/SDKAdapter/BandPalette.h").read_text()
        self.assertIn('#include "BandPalette.def"', header)
        views = (gen.ADAPTER / "include/SDKAdapter/LivePageViews.h").read_text()
        self.assertNotIn("theme.neon.src", views)
        self.assertIn("bandRgba(slot)", views)
        rows = gen.band_palette()
        self.assertEqual([r[0] for r in rows][:1], [0])
        with tempfile.TemporaryDirectory() as tmp:
            stage = Path(tmp)
            files = gen.build(MPCKIT, stage)
            bars = {p.name: Image.open(p).convert("RGB").getpixel((20, 14)) for p in stage.glob("eq_band_bar_*.png")}
        eq =files["tab01/screen01.json"]["tui"]["componentDefinition"]["componentsData"]
        for i in range(24):
            _, rgb, name = gen.band_colour(i)
            bar = next(c for c in eq if c["componentData"]["name"] == f"band {i + 1} enabled")
            self.assertEqual(bar["componentData"]["data"]["image"], f"eq_band_bar_{name}.png")
            pixel = bars[f"eq_band_bar_{name}.png"]
            self.assertEqual(pixel, (rgb >> 16, rgb >> 8 & 255, rgb & 255), f"slot {i + 1}")

        # the design colours: band 1 purple, 4 yellow, 8 teal, 12 blue, 18 pink (platform/MPC/UI/Screens/EQPage/references/revised.png)
        self.assertEqual([gen.band_colour(s)[2] for s in (0, 3, 7, 11, 17)], ["purple", "yellow", "teal", "blue", "pink"])


class CommittedSkin(unittest.TestCase):
    def test_preview_includes_overlay_hooks(self):
        screens = {str(path.relative_to(ROOT / "skin")): json.loads(path.read_text())
                   for path in (ROOT / "skin").glob("tab*/screen01.json")}
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "preview"
            args = ["generate-eq-skin.py", "--mpckit", str(MPCKIT), "--out", str(out)]
            with patch.object(gen, "build", side_effect=lambda *_: {**screens, "@header": "preview", "@qlinks": "preview"}), patch("builtins.print"):
                with patch.object(sys, "argv", args):
                    self.assertEqual(gen.main(), 0)
                for source in (ROOT / "skin/resources").iterdir():
                    if gen.HOOK_PICTURES.fullmatch(source.name):
                        self.assertEqual((out / "resources" / source.name).read_bytes(), source.read_bytes())
                with patch.object(sys, "argv", args + ["--check"]):
                    self.assertEqual(gen.main(), 0)
                    (out / "resources/eq_overlay_instance.png").unlink()
                    self.assertEqual(gen.main(), 1)

    def test_preview_keeps_source_header_untouched(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "preview"
            source = Path(tmp) / gen.TARGETS_H.name
            source.write_text("original")
            args = ["generate-eq-skin.py", "--mpckit", str(MPCKIT), "--out", str(out)]
            with patch.object(gen, "TARGETS_H", source), patch.object(gen, "build", side_effect=lambda *_: {"@header": "preview", "@qlinks": "preview"}), patch("builtins.print"):
                with patch.object(sys, "argv", args):
                    self.assertEqual(gen.main(), 0)
                self.assertEqual(source.read_text(), "original")
                exported = out / source.name
                self.assertEqual(exported.read_text(), "preview")
                with patch.object(sys, "argv", args + ["--check"]):
                    self.assertEqual(gen.main(), 0)
                    exported.write_text("stale")
                    self.assertEqual(gen.main(), 1)
                    self.assertEqual(exported.read_text(), "stale")


    def test_skin_directory_is_current(self):
        files = generated()
        self.assertEqual(gen.TARGETS_H.read_text(), files.pop("@header"))
        self.assertEqual(gen.QLINK_TARGETS_H.read_text(), files.pop("@qlinks"))
        for name, value in files.items():
            self.assertEqual((ROOT / "skin" / name).read_text(), gen.dump(value), f"skin/{name} is stale: run tools/generate-eq-skin.py")


if __name__ == "__main__":
    args = sys.argv[1:]
    if "--mpckit" in args:
        i = args.index("--mpckit")
        MPCKIT = Path(args[i + 1]).resolve()
        del args[i:i + 2]
    elif os.environ.get("MPCKIT"):
        MPCKIT = Path(os.environ["MPCKIT"]).resolve()
    else:
        raise SystemExit(__doc__)
    unittest.main(argv=[sys.argv[0]] + args)
