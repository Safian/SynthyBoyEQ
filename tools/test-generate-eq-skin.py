#!/usr/bin/env python3
"""Targeted checks of tools/generate-eq-skin.py.

usage: test-generate-eq-skin.py --mpckit MPCKIT_DIR   (or MPCKIT=DIR in the environment)
Checks: params.lock is the same ordered list HostParams.h registers; every generated `Parameter N` exists and is not the reserved
index; the Overlay Instance handle is the index of overlay_instance; the Q-Link maps and band colour bars bind the right ids; marker and
instance rectangles / pictures equal AnalyzerPages in MpcKitAnalyzer.h; only gated modal lists overlap GPU overlay rectangles; the committed
skin/ equals the generator output.
"""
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
        view_ids = re.findall(r'^\s*(?:flt|norm|integer|flag|choice)\("(\w+)",', tail, re.M)
        literals = [i for i in re.findall(r'^\s*(?:flt|norm|integer|flag|choice)\("(\w+)",', head, re.M) if i != "reserved"]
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
        appended = slots.pop()
        self.assertEqual(appended, ("selected_flatTiltSlope", "b", "flatTiltSlope"))
        expected += params + [s[0] for s in slots] + [f"{prefix}{n}_{key}" for n in range(1, 25) for _, prefix, key in slots]
        self.assertEqual(expected, list(host.index)[:635], "params.lock differs from the HostParams.h / AdvancedHostFields.def registration order")
        proxy, prefix, key = appended
        self.assertEqual(expected + view_ids + [proxy] + [f"{prefix}{n}_{key}" for n in range(1, 25)], list(host.index))
        self.assertEqual(host.index["view_range"], 635)
        self.assertEqual(host.index["out_gainScale"], 503)
        self.assertEqual(host.index["view_list"], 654)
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

    def tabs(self):
        return {name: self.files[f"tab{n:02d}/screen01.json"] for n, name in enumerate(gen.TABS, 1)}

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
            self.assertTrue(ident.endswith(("filterType", "placement")) or ident in self.host.choices, ident)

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

    def test_eq_panel_tracks_numbered_slot(self):
        parts = self.tabs()["EQ"]["tui"]["componentDefinition"]["componentsData"]
        readouts = {item["componentData"]["name"]: item for item in parts}
        types = gen.binding_names(r"types")
        flat_tilt = types.index("FlatTilt")
        selector = self.host.selected("band")
        replacements = {entry["key"]: entry["value"]
                        for entry in self.files["tui-common.json"]["pageData"]["replacementStrings"]}
        for band in range(1, gen.CHIP_BANDS + 1):
            slot = f"b{band}_"
            frequency, gain, q, slope = (self.host.index[slot + key]
                                         for key in ("frequencyHz", "gainDb", "q", "flatTiltSlope"))
            filter_type = self.host.p(slot + "filterType")
            self.assertEqual(replacements[filter_type], replacements[self.host.selected("filterType")])
            type_icon = readouts[f"filter type icon band {band}"]
            self.assertEqual(visibility(type_icon)[selector], {band - 1})
            self.assertEqual(type_icon["componentData"]["data"]["handleName"], filter_type)
            for kind in ("dial", "value"):
                for caption, index in (("Freq", frequency), ("Gain", gain), ("Q", q), ("Tilt Slope", slope)):
                    control = readouts[f"{caption} {kind} band {band}"]
                    self.assertEqual(visibility(control)[selector], {band - 1})
                    self.assertIn(index, handles(control))
                self.assertEqual(visibility(readouts[f"Q {kind} band {band}"])[filter_type], set(range(flat_tilt)))
                self.assertEqual(visibility(readouts[f"Tilt Slope {kind} band {band}"])[filter_type], {flat_tilt})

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

    def test_new_controls_are_bound(self):
        """Every action / extra parameter appended after index 366 has its native control in the right tab (EQ toolbar and strip, Dynamic options, Stereo mono)."""
        wanted = {"EQ": ["act_undo", "act_redo", "ab_slot", "act_ab_copy", "split_mode", "act_band_split", "selected_solo",
                         "act_band_duplicate", "act_band_add", "act_band_delete", "selected_cutSlopeFine", "selected_cutMode", "phase_mode", "phase_quality",
                         "adv_state", "view_range", "view_zoom", "act_zoom_in", "act_zoom_out", "view_piano", "view_scale_root", "view_scale", "view_list", "view_sketch", "view_fullscreen", "view_multi",
                         "view_spectrum", "view_keys", "chip_page", "act_chip_prev", "act_chip_next"],
                  "DYNAMIC": ["selected_dynamic_mode", "selected_dynamic_detector", "selected_dynamic_trigger", "selected_dynamic_autoTiming",
                              "selected_dynamic_autoThreshold", "selected_dynamic_hpf", "selected_dynamic_lpf", "sidechain_listen", "spectral_enabled", "spectral_fft",
                              "spectral_thresholdDb", "spectral_rangeDb", "spectral_density", "spectral_tilt", "spectral_attackMs", "spectral_releaseMs",
                              "spectral_autoTiming", "spectral_autoThreshold", "spectral_autoRange", "spectral_stereoLink", "adv_state"],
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
                if ident == "selected_flatTiltSlope":
                    for band in range(1, gen.CHIP_BANDS + 1):
                        self.assertIn(self.host.index[f"b{band}_flatTiltSlope"], bound)
                else:
                    self.assertIn(self.host.index[ident], bound, f"{ident} has no control")

    def test_control_ownership(self):
        def bound(tab, key):
            parts = self.tabs()[tab]["tui"]["componentDefinition"]["componentsData"]
            return [item for item in parts if self.host.index[key] in handles(item)]

        for tab in ("STEREO", "OUTPUT"):
            self.assertEqual([x["componentData"]["name"] for x in bound(tab, "STEREO_balance")],
                             ["Balance dial", "Balance value"])
        self.assertEqual([x["componentData"]["name"] for x in bound("STEREO", "OUTPUT_bypass")], ["power"])
        pair = bound("STEREO", "stereo_link")
        self.assertEqual([x["componentData"]["data"]["buttonId"] for x in pair], [0, 1])
        self.assertTrue(all(x["componentData"]["data"]["numButtonsInGroup"] == 2 for x in pair))
        multi = bound("EQ", "view_multi")
        self.assertEqual(len(multi), 2)
        for fullscreen in (0, 1):
            gate = f"IndexedEnabling/{fullscreen}/2/{self.host.p('view_fullscreen')}"
            active = [x for x in multi if gate in x["bounds"]["additionalInvalidatingHandles"]]
            self.assertEqual(len(active), 1)
            self.assertEqual("IndexedEnabling/1/2/Local/2/toolbarMore" in
                             active[0]["bounds"]["additionalInvalidatingHandles"], bool(fullscreen))

    def test_stereo_per_band_view_has_the_band_dial(self):
        self.assertIn(self.host.index["selected_band"], handles(self.tabs()["STEREO"]["tui"]))

    def test_local_views_are_complete(self):
        """Each UI-only view (Local/N/id) has a radio with every step and conditional parts that name the same handle and count."""
        for tab, screen in self.tabs().items():
            parts = screen["tui"]["componentDefinition"]["componentsData"]
            switch = {c["componentData"]["data"].get("handleName") for c in parts if str(c["componentData"]["data"].get("handleName", "")).startswith("Local/")}
            conditional = {h for c in parts for h in c["bounds"].get("additionalInvalidatingHandles", [])}
            for handle in switch:
                count = int(handle.split("/")[1])
                for step in range(count):
                    self.assertIn(f"IndexedEnabling/{step}/{count}/{handle}", conditional, f"{tab}: no part for view {step} of {handle}")
            for h in conditional:
                if "/Local/" in h:
                    self.assertIn(h.split("/", 3)[3], switch, f"{tab}: {h} has no switch")

    def test_overlay_instance_handle(self):
        for tab, screen in self.tabs().items():
            parts = {c["componentData"]["name"]: c for c in screen["tui"]["componentDefinition"]["componentsData"]}
            strip = parts["Overlay Instance"]["componentData"]["data"]
            self.assertEqual(strip["handleName"], f"Parameter {self.host.index['overlay_instance']}", tab)
            self.assertEqual((strip["numFrames"], strip["imageType"]), (33, "FilmStrip"))

    def test_band_bars_and_qlinks(self):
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
        links = self.tabs()["EQ"]["qlinks"]["Q-Links"]
        for field in self.host.bands:
            if field["qlink"]:
                self.assertEqual(links[f"Q-Link {field['qlink']}"], self.host.index[f"selected_{field['key']}"])
        dynamic = self.tabs()["DYNAMIC"]["qlinks"]["Q-Links"]
        self.assertEqual(dynamic["Q-Link 1"], self.host.index["selected_dynamic_thresholdDb"])
        self.assertEqual(self.tabs()["OUTPUT"]["qlinks"]["Q-Links"]["Q-Link 1"], self.host.index["OUTPUT_inputGainDb"])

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
                # Artwork, panel backgrounds and modal drawers layer intentionally.
                if info["type"].startswith(("eq list panel ", "nativePanel")) or info["type"] == "Image":
                    continue
                x, y, w, h = map(int, item["bounds"]["bounds"].split())
                cells.append((info["name"], visibility(item), x, y, x+w, y+h))
            for a, b in itertools.combinations(cells, 2):
                if a[4] <= b[2] or b[4] <= a[2] or a[5] <= b[3] or b[5] <= a[3]:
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
        # Output already displays the full Phase Quality text on both MPCs.
        eq_taps = next(i for i in parts("EQ") if i["componentData"]["name"] == "phase taps")
        output_quality = next(i for i in parts("OUTPUT") if i["componentData"]["name"] == "phase quality")
        self.assertEqual(eq_taps["bounds"]["bounds"].split()[2:], output_quality["bounds"]["bounds"].split()[2:])
        more = [i["componentData"]["data"] for i in parts("EQ")
                if i["componentData"]["data"].get("handleName") == "Local/2/toolbarMore"]
        self.assertEqual([d["numButtonsInGroup"] for d in more], [1])
        self.assertEqual(sum(self.host.index["selected_dynamic_enabled"] in handles(i)
                             for i in parts("DYNAMIC")), 2)  # Bypass and On
        names = [i["componentData"]["name"] for i in parts("ANALYZER")]
        for name, count in (("fft size", 2), ("window", 2), ("Range dial", 2),
                            ("Smoothing dial", 2), ("Speed dial", 1)):
            self.assertEqual(names.count(name), count, name)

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
                    for left, top, right, bottom in rects:
                        self.assertTrue(x >= right or y >= bottom or x+w <= left or y+h <= top, (name, info["name"]))
                    rects.append((x, y, x+w, y+h))
                if info["type"] == "Label":
                    continue
                data = info["data"].get("handleName")
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                target = mapping.get(data, data)
                if target in names and target != mode_handle:
                    self.assertEqual(info["type"].startswith("eqDropdown_"), target in choices, names[target])
                    shown.append(names[target])
            self.assertCountEqual(shown, ["analyzer_" + suffix for suffix in expected[name].split()], name)

    def test_in_page_lists(self):
        """Each dropdown opens exactly its panel, with one zero-based radio step per choice (SDK 6.4)."""
        flag = self.host.p("view_list")
        data = self.files["tui-common.json"]["pageData"]
        definitions = {d["key"]: d["value"] for d in data["componentDefinitions"]["localComponentDefinitions"]}
        choices = {r["key"]: r["value"] for r in data["replacementStrings"]}
        self.assertNotIn(flag, choices)
        header = self.files["@header"]
        targets = re.search(r"choiceListTargets\[\]=\{([0-9,]+)\}", header).group(1).split(",")
        owners = re.search(r"choiceListTabs\[\]=\{([0-9,]+)\}", header).group(1).split(",")
        self.assertEqual(len(owners), len(targets))
        self.assertIn(f"choiceListCount={len(targets)};", header)
        view = (gen.ADAPTER / "include/SDKAdapter/HostView.h").read_text()
        self.assertRegex(view, rf"choiceListSteps\s*=\s*{gen.LIST_STEPS};")
        seen = set()
        for tab, screen in self.tabs().items():
            parts = screen["tui"]["componentDefinition"]["componentsData"]
            opened, panels = set(), set()
            for item in parts:
                kind = item["componentData"]["type"]
                mapping = {m["key"]: m["value"] for m in item["handle remapping"]["map"]}
                if kind.startswith("eqDropdown_"):
                    definition = definitions[kind]
                    self.assertFalse(definition["actions"])
                    focus, opener = definition["componentsData"][-2:]
                    self.assertEqual(focus["componentData"]["type"], "Focus")
                    self.assertEqual(focus["bounds"]["whenVisible"], "WhenFocussed")
                    self.assertEqual(focus["bounds"]["acceptsHWFocus"], "No")
                    self.assertEqual(focus["bounds"]["bounds"], opener["bounds"]["bounds"])
                    self.assertEqual(item["bounds"]["acceptsHWFocus"], "Yes")
                    self.assertEqual(opener["bounds"]["acceptsHWFocus"], "No")
                    button = opener["componentData"]
                    self.assertEqual(button["type"], "Button")
                    action = button["data"]
                    k = action["buttonId"]
                    self.assertTrue(0 < k < gen.LIST_STEPS)
                    self.assertEqual((mapping[action["handleName"]], action["numButtonsInGroup"]), (flag, gen.LIST_STEPS))
                    target = "Parameter " + targets[k - 1]
                    if "_filter_" in kind:
                        self.assertEqual(target, self.host.selected("filterType"))
                        [slot] = visibility(item)[self.host.selected("band")]
                        self.assertEqual(mapping["Data"], self.host.p(f"b{slot + 1}_filterType"))
                    else:
                        self.assertEqual(mapping["Data"], target)
                    opened.add(k)
                if not kind.startswith("eq list panel "):
                    self.assertFalse(panels, f"{tab}: panels must be drawn last")
                    continue
                k = int(kind.split()[-1])
                self.assertNotIn(k, seen, f"list {k} would cover another tab's markers")
                self.assertEqual(int(owners[k - 1]), gen.TABS.index(tab))
                self.assertNotIn(k, panels)
                panels.add(k)
                self.assertEqual(item["bounds"]["showWhenDataModelInvalid"], "Hide")
                self.assertEqual(item["bounds"]["bounds"], "0 -110 1280 800")
                self.assertEqual(item["bounds"]["additionalInvalidatingHandles"], [f"IndexedEnabling/{k}/{gen.LIST_STEPS}/{flag}"])
                self.assertEqual(mapping, {"Data": "Parameter " + targets[k - 1], "Flag": flag})
                close, drawer, *rows = definitions[kind]["componentsData"]
                dismiss = close["componentData"]["data"]
                self.assertEqual((dismiss["handleName"], dismiss["buttonId"], dismiss["numButtonsInGroup"]), ("Flag", 0, gen.LIST_STEPS))
                self.assertEqual(close["bounds"]["bounds"], "0 0 1280 800")
                self.assertEqual(close["bounds"]["acceptsHWFocus"], "No")
                # The opaque drawer occludes the GPU detector's left marker and instance on this tab only.
                self.assertTrue(drawer["componentData"]["data"]["colour"].startswith("ff"))
                x, y, w, h = map(int, drawer["bounds"]["bounds"].split())
                for page in [self.pages[tab]] + ([self.pages["EQ FULL"]] if tab == "EQ" else []):
                    for mx, my, mw, mh in (page["left"][0], page["instance"]):
                        self.assertTrue(x <= mx and mx + mw <= x + w and y <= my and my + mh <= y + h)
                    self.assertLessEqual(x + w, page["right"][0][0])
                texts = choices[mapping["Data"]]
                self.assertEqual(len(rows), len(texts) * 3)
                for i, text in enumerate(texts):
                    label, tap, dismiss_current = rows[3*i:3*i+3]
                    self.assertEqual(label["componentData"]["data"]["text"], text)
                    self.assertEqual(label["componentData"]["data"]["handleName"], "Data")
                    self.assertEqual(label["bounds"]["acceptsHWFocus"], "No")
                    self.assertEqual(tap["componentData"]["type"], "Button")
                    action = tap["componentData"]["data"]
                    self.assertEqual((action["handleName"], action["buttonId"], action["numButtonsInGroup"]), ("Data", i, len(texts)))
                    self.assertEqual(dismiss_current["componentData"]["type"], "Button")
                    self.assertEqual(dismiss_current["componentData"]["data"], dismiss)
                    self.assertEqual(dismiss_current["bounds"]["bounds"], tap["bounds"]["bounds"])
                    self.assertEqual(dismiss_current["bounds"]["acceptsHWFocus"], "No")
                    self.assertEqual(visibility(dismiss_current), {mapping["Data"]: {i}})
                    tx, ty, tw, th = map(int, tap["bounds"]["bounds"].split())
                    self.assertTrue(x <= tx and tx + tw <= x + w and 110 <= ty and ty + th <= 738)
            self.assertEqual(opened, panels, tab)
            seen.update(opened)
        self.assertEqual(seen, set(range(1, len(targets) + 1)))

    def test_native_widgets_stay_out_of_the_overlay(self):
        hidden = f"IndexedEnabling/0/2/Parameter {self.host.index['view_fullscreen']}"
        for tab, screen in self.tabs().items():
            # the EQ tab has a second, larger overlay page while the graph is fullscreen: only the widgets that stay visible then (the toolbar) are checked against it
            regions = [(self.pages[tab]["region"], False)] + ([(self.pages["EQ FULL"]["region"], True)] if tab == "EQ" else [])
            for region, fullscreen in regions:
              ox0, oy0, ox1, oy1 = region[0], region[1] - 110, region[0] + region[2], region[1] - 110 + region[3]
              for c in screen["tui"]["componentDefinition"]["componentsData"]:
                name = c["componentData"]["name"]
                if c["componentData"]["type"].startswith("eq list panel "):  # modal geometry checked by test_in_page_lists
                    continue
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
            pills = Image.open(stage / "eq_band_pills.png").convert("RGB")
            pill_h = pills.height // 24
            self.assertEqual(pills.height, pill_h * 24)
            # the BAND pill: frame i carries the colour of slot i on its outline (left end, mid height) and is bound to selected_band
            for i in range(24):
                rgb = gen.band_colour(i)[1]
                got = pills.getpixel((1, i * pill_h + pill_h // 2))
                self.assertTrue(all(abs(a - b) <= 40 for a, b in zip(got, (rgb >> 16, rgb >> 8 & 255, rgb & 255))), f"pill frame {i + 1}: {got}")
        eq =files["tab01/screen01.json"]["tui"]["componentDefinition"]["componentsData"]
        for i in range(24):
            _, rgb, name = gen.band_colour(i)
            bar = next(c for c in eq if c["componentData"]["name"] == f"band {i + 1} enabled")
            self.assertEqual(bar["componentData"]["data"]["image"], f"eq_band_bar_{name}.png")
            pixel = bars[f"eq_band_bar_{name}.png"]
            self.assertEqual(pixel, (rgb >> 16, rgb >> 8 & 255, rgb & 255), f"slot {i + 1}")
        pill = next(c for c in eq if c["componentData"]["name"] == "band pill")
        self.assertEqual((pill["componentData"]["data"]["imageType"], pill["componentData"]["data"]["numFrames"]), ("FilmStrip", 24))
        self.assertEqual(pill["componentData"]["data"]["handleName"], gen.Host().selected("band"))
        # the design colours: band 1 purple, 4 yellow, 8 teal, 12 blue, 18 pink (platform/MPC/UI/Screens/EQPage/references/revised.png)
        self.assertEqual([gen.band_colour(s)[2] for s in (0, 3, 7, 11, 17)], ["purple", "yellow", "teal", "blue", "pink"])


class CommittedSkin(unittest.TestCase):
    def test_preview_includes_overlay_hooks(self):
        screens = {str(path.relative_to(ROOT / "skin")): json.loads(path.read_text())
                   for path in (ROOT / "skin").glob("tab*/screen01.json")}
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp) / "preview"
            args = ["generate-eq-skin.py", "--mpckit", str(MPCKIT), "--out", str(out)]
            with patch.object(gen, "build", side_effect=lambda *_: {**screens, "@header": "preview"}), patch("builtins.print"):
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
            with patch.object(gen, "TARGETS_H", source), patch.object(gen, "build", side_effect=lambda *_: {"@header": "preview"}), patch("builtins.print"):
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
