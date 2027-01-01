#!/usr/bin/env python3
"""Checks every key that is matched by its text only, where a typo breaks something without a build error.

usage: tools/check-keys.py [--skin DIR]

Skin     widget keys and enum strings (the MPC reads an unknown enum as the first entry), component names, handles after
         the remapping chain, step counts of button groups and visibility gates, local flags, pictures.
Modules  module.json: versions of the dependencies; parameters.json: delegated owners, the values CMake reads, option lists.
State    every member of the saved structures stands in the writer, the reader and the comparison.
Exit code 1 when anything is wrong. Rules of the skin format: SDK docs/ui-reference.md (1.6, 4.5, 5.2, 6, 7).
"""
import argparse
import importlib.util
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HEX = re.compile(r"0|[0-9a-f]{8}")
YES_NO = ("Yes", "No", "Children")
ENUMS = {
    "acceptsHWFocus": YES_NO, "showWhenDataModelInvalid": ("Show", "Hide", "HideOnInvalidName"),
    "whenVisible": ("Always", "WhenFocussed", "WhenNotFocussed"), "boundsType": ("Absolute", "Proportional", "Relative"),
    "onAction": ("Invalid", "Mouse Down", "Double Click", "Enter Pressed", "Focus Lost"),
    "handler": ("Q-Link", "Show Overlay", "Toggle Switch", "Focus Lost"),
    "knobType": ("FilmStrip", "ValueSlider", "GenericLegacy", "GenericNoLabel", "RotatingImage"),
    "dragOrientation": ("Horizontal", "Vertical", "AbsoluteRotaryKnob"), "gestureBehaviour": ("Instant", "Hold"),
    "case": ("Original", "Upper Case", "Lower Case"), "imageType": ("Regular", "FilmStrip"),
    "name:font": ("Titillium Web", "Roboto", "Nexa"),
}
JUSTIFY = {"left", "right", "horizontallyCentred", "top", "bottom", "verticallyCentred", "horizontallyJustified"}
# Keys of the widgets this skin uses: {type: {version: keys}}.
WIDGETS = {
    "Button": {2: {"version", "onImage", "offImage", "buttonId", "numButtonsInGroup", "handleName", "gestureBehaviour"}},
    "Label": {1: {"version", "textStyle", "type", "handleName"}},
    "Focus": {1: {"version", "backgroundColour", "outlineColour", "backgroundInset", "outlineThickness"}},
    "MenuOverlay": {1: {"version", "actions", "withNumbers", "handleName"}},
}
PICTURE_KEYS = ("onImage", "offImage", "image", "filmStrip", "foregroundImage", "backgroundImage")
MODIFIER = re.compile(r"(?:Hold|Invert|NonZero|ResetOnGestureEnd|FromGesture|DisableCoarseIncrement|FilterEmptyStrings)/"
                      r"|IndexedEnabling/\d+/\d+/|RangedEnabling/\d+/\d+/\d+/|(?:WithName|WithPrefix|WithSuffix|AffineMap|DisplayValue)\[[^\]]*\]/")


def split_handle(handle):
    """(modifiers, base) of `Modifier/.../base`."""
    at = 0
    while (match := MODIFIER.match(handle, at)):
        at = match.end()
    return handle[:at], handle[at:]


def remap(handle, mapping):
    modifiers, base = split_handle(handle)
    if handle in mapping:
        return mapping[handle]
    if base in mapping:
        return modifiers + mapping[base]
    return handle


def host_steps(gen):
    """{host id: number of steps}; a continuous value has no entry."""
    host, steps = gen.Host(), {}
    source = gen.HOST_PARAMS_H.read_text()
    flags = set(re.findall(r'flag\("(\w+)"', source))
    for line in gen.ADVANCED_DEF.read_text().splitlines():
        if re.match(r"ADV_(PARAM|SLOT)\(Bool,", line):
            flags.add(re.findall(r'"([^"]*)"', line)[0])
    per_slot = {"filterType": len(gen.binding_names("typeNames")), "placement": len(gen.binding_names("placementNames")), "enabled": 2,
                "swap": 2, "bypass": 2, "polarity": 2}
    for ident in host.index:
        key = re.sub(r"^(b\d+|d\d+|selected_dynamic|selected|DYNAMIC|STEREO|OUTPUT)_", "", ident)
        if ident in host.choices:
            steps[ident] = len(host.choices[ident])
        elif ident in flags:
            steps[ident] = 2
        elif key in per_slot:
            steps[ident] = per_slot[key]
        elif f"selected_dynamic_{key}" in host.choices:
            steps[ident] = len(host.choices[f"selected_dynamic_{key}"])
        elif f"selected_{key}" in host.choices:
            steps[ident] = len(host.choices[f"selected_{key}"])
    steps["selected_band"] = gen.CHIP_BANDS
    steps.update({f"view_list_{k}": len(gen.LIST_GATE) for k in range(1, gen.LIST_SLOTS + 1)})
    steps.update({f"view_list_row_{r}": 2 for r in range(1, gen.LIST_ROWS + 1)})
    return list(host.index), steps


class Skin:
    def __init__(self, folder, gen):
        self.folder, self.errors, self.pictures, self.used = folder, [], set(), set()
        self.ids, self.steps = host_steps(gen)
        common = json.loads((folder / "tui-common.json").read_text())["pageData"]
        self.definitions = {d["key"]: d["value"] for d in common["componentDefinitions"]["localComponentDefinitions"]}
        self.strings = {r["key"]: r["value"] for r in common["replacementStrings"]}
        self.count, self.parameters = 0, set()

    def error(self, where, text):
        line = f"skin {where}: {text}"
        if line not in self.errors:
            self.errors.append(line)

    # ------------------------------------------------------------ values that are only matched by their text
    def texts(self, value, where, key=""):
        if isinstance(value, dict):
            if "font" in value and value["font"].get("name") not in ENUMS["name:font"]:
                self.error(where, f"unknown font {value['font'].get('name')!r}")
            for name, inner in value.items():
                self.texts(inner, where, name)
        elif isinstance(value, list):
            for inner in value:
                self.texts(inner, where, key)
        elif isinstance(value, str):
            if key in ENUMS and value not in ENUMS[key]:
                self.error(where, f"{key}: unknown value {value!r}")
            if key.lower().endswith("colour") and not HEX.fullmatch(value):
                self.error(where, f"{key}: {value!r} is no AARRGGBB colour")
            if key == "justification" and not set(value.split()) <= JUSTIFY:
                self.error(where, f"justification: {value!r}")
            if key in PICTURE_KEYS and value:
                self.pictures.add(value)

    # ------------------------------------------------------------ one component, handles resolved up to the tab
    def handle(self, handle, where, maps, local):
        for mapping in reversed(maps):
            handle = remap(handle, mapping)
        modifiers, base = split_handle(handle)
        steps = None
        if match := re.fullmatch(r"Parameter (\d+)", base):
            index = int(match.group(1))
            if index >= len(self.ids):
                self.error(where, f"{base} does not exist")
                return handle, None
            self.parameters.add(self.ids[index])
            steps = self.steps.get(self.ids[index])
            base = f"{base} ({self.ids[index]})"
        elif match := re.fullmatch(r"Local/(\d+)/(\w+)", base):
            steps = int(match.group(1))
            local.setdefault(match.group(2), {"ranges": set(), "set": False, "read": False})["ranges"].add(steps)
        else:
            self.error(where, f"handle {handle!r} is bound to nothing")
            return handle, None
        for gate in re.finditer(r"IndexedEnabling/(\d+)/(\d+)/|RangedEnabling/(\d+)/(\d+)/(\d+)/", modifiers):
            g = [int(x) for x in gate.groups() if x is not None]
            last, count = (g[0], g[1]) if len(g) == 2 else (g[1], g[2])
            if last >= count or (steps or count) != count:
                self.error(where, f"gate {gate.group(0)} on {base}, which has {steps} steps")
        return handle, steps

    def component(self, body, where, maps, local, page):
        self.texts(body.get("backgroundData", {}), where)
        for action in body.get("actions", []):
            self.texts(action, where)
            if action["handler"] == "Show Overlay":
                self.name(action["additionalData"], where)
            if action["handleName"]:
                self.handle(action["handleName"], where, maps, local)
                if "Local/" in action["handleName"]:
                    local[action["handleName"].split("/")[-1]]["set"] = True
        for entry in body["componentsData"]:
            self.entry(entry, where, maps, local, page)

    def name(self, name, where):
        self.used.add(name)
        if name not in self.definitions:
            self.error(where, f"component {name!r} is not defined")
            return None
        return self.definitions[name]

    def entry(self, entry, where, maps, local, page):
        self.count += 1
        info = entry["componentData"]
        kind, data, where = info["type"], info["data"], f"{where} > {info['name']}"
        self.texts(entry["bounds"], where)
        self.texts(data, where)
        mapping = {m["key"]: m["value"] for m in entry["handle remapping"]["map"]}
        inner = maps + [mapping]
        for gate in entry["bounds"].get("additionalInvalidatingHandles", []):
            handle, _ = self.handle(gate, where, inner, local)
            if "Local/" in handle:
                local[handle.split("/")[-1]]["read"] = True
        native = kind in WIDGETS or kind in ("Image", "Knob", "KnobOverlay")
        if kind in WIDGETS:
            keys = set(data)
            expected = WIDGETS[kind].get(data.get("version"))
            if expected is None or keys - expected - ({"text"} if data.get("type") == "Text" else set()) or expected - keys:
                self.error(where, f"{kind} version {data.get('version')}: keys {sorted(keys ^ (expected or set()))}")
        if kind == "Label" and data["type"] not in ("Name", "Value", "Text"):
            self.error(where, f"label type {data['type']!r}")
        steps = None
        if data.get("handleName") and native:
            handle, steps = self.handle(data["handleName"], where, inner, local)
            if "Local/" in handle and kind == "Button":
                local[handle.split("/")[-1]]["set"] = True
        if kind == "Button":
            group, button = data["numButtonsInGroup"], data["buttonId"]
            wanted = max(group, 2)
            if steps != wanted or not 0 <= button < wanted:
                self.error(where, f"button {button} of {group} on a value with {steps} steps")
        if not native:
            body = self.name(kind, where)
            if body:
                if mapping:
                    text = json.dumps(body)
                    for key in mapping:
                        if json.dumps(key)[1:-1] not in text:
                            self.error(where, f"remapping key {key!r} is not used by {kind!r}")
                self.component(body, where, inner, local, page)
        elif mapping and data.get("handleName") is not None:
            for key in mapping:
                gates = " ".join(entry["bounds"].get("additionalInvalidatingHandles", []))
                if key != split_handle(data["handleName"])[1] and key not in gates:
                    self.error(where, f"remapping key {key!r} is not used")

    def check(self):
        for number in range(1, 6):
            screen = json.loads((self.folder / f"tab{number:02d}/screen01.json").read_text())
            tab, local = screen["tui"]["tabName"], {}
            self.component(screen["tui"]["componentDefinition"], tab, [], local, number)
            for name, state in local.items():
                if len(state["ranges"]) != 1:
                    self.error(tab, f"local flag {name}: ranges {sorted(state['ranges'])}")
                if not state["set"]:
                    self.error(tab, f"local flag {name} is read but no control sets it")
            for knob, index in screen["qlinks"]["Q-Links"].items():
                if not re.fullmatch(r"Q-Link ([1-9]|1[0-6])", knob) or index != -1 and self.ids[index:index + 1] != [f"q_{tab.lower()}_{knob.split()[1]}"]:
                    self.error(tab, f"{knob} = {index}")
        # The value editor and the popups of the lists are opened by name with the touched value as Data.
        for name in sorted(self.used & set(self.definitions)):
            if re.search('"(Knob|Menu)Overlay"', json.dumps(self.definitions[name])):
                self.component(self.definitions[name], name, [{"Data": "Parameter 1"}], {}, 0)
        for name in sorted(set(self.definitions) - self.used):
            self.error("tui-common", f"component {name!r} is never used")
        for key, value in self.strings.items():
            ident = self.ids[int(key.split()[1])]
            if self.steps.get(ident, len(value)) != len(value):
                self.error("tui-common", f"{key} ({ident}): {len(value)} texts for {self.steps[ident]} steps")
        files = {p.name for p in (self.folder / "resources").iterdir()}
        for name in sorted(self.pictures - files):
            self.error("resources", f"picture {name} is missing")
        for name in sorted(files - self.pictures):
            self.error("resources", f"picture {name} is never used")
        return self.errors


def modules():
    errors = []
    manifests = {p.parent.name: json.loads(p.read_text()) for p in (ROOT / "modules").glob("*/module.json")}
    for name, manifest in sorted(manifests.items()):
        if manifest["name"] != name:
            errors.append(f"{name}: module.json names {manifest['name']}")
        for dependency in manifest.get("dependencies", []):
            actual = manifests.get(dependency["name"], {}).get("version")
            if dependency.get("version", actual) != actual:
                errors.append(f"{name}: names {dependency['name']} {dependency['version']}, the module is {actual}")
    for path in sorted((ROOT / "modules").glob("*/parameters.json")):
        table = json.loads(path.read_text())
        module = path.parent.name
        cmake = (path.parent / "CMakeLists.txt").read_text()
        for match in re.finditer(r'string\(JSON \w+ GET "\$\{MODULE_SCHEMA\}" ([\w ]+)\)', cmake):
            node = table
            for key in match.group(1).split():
                node = node.get(key) if isinstance(node, dict) else None
            if node is None:
                errors.append(f"{module}: CMakeLists.txt reads the missing key {match.group(1)!r}")
        for key, value in table.items():
            if value.get("status") == "delegated":
                owner = path.parent / value["owner"]
                if not owner.is_file() or value["key"] not in json.loads(owner.read_text()):
                    errors.append(f"{module}.{key}: owner {value['owner']} has no key {value['key']!r}")
            definition = value.get("definition", {})
            options = definition.get("options", definition.get("choices"))
            default = definition.get("default")
            if options and default is not None and default not in options:
                errors.append(f"{module}.{key}: the default {default!r} is no option")
            if "min" in definition and "max" in definition and not definition["min"] <= definition.get("default", definition["min"]) <= definition["max"]:
                errors.append(f"{module}.{key}: the default lies outside min..max")
    return errors


# structure: (header, members that are left out on purpose)
STATE = {
    "LimiterConfig": ("modules/Limiter/include/Limiter/Limiter.h", ()),
    "OutputConfig": ("modules/OutputProcessing/include/OutputProcessing/OutputProcessing.h", ("monitor", "delta")),
    "AdvancedConfig": ("plugin/SignalChain/include/SignalChain/SignalChain.h", ()),
    "SpectralConfig": ("modules/SpectralDynamics/include/SpectralDynamics/SpectralDynamics.h", ("delta",)),   # a way to listen
    "DynamicConfig": ("modules/DynamicEQ/include/DynamicEQ/DynamicEQ.h", ("staticGainDb","slope")),   # derived from the band (behindBand)
    "BandConfig": ("modules/ParametricEQ/include/ParametricEQ/ParametricEQ.h", ()),
}


def members(header, name):
    body = re.search(r"struct " + name + r"\s*\{(.*?)\};", re.sub(r"//.*", "", (ROOT / header).read_text()), re.S).group(1)
    names = []
    for statement in body.split(";"):
        flat = re.sub(r"\{[^}]*\}", "", statement)
        if "(" in flat or not flat.strip():
            continue
        for part in flat.split(","):
            names.append(re.findall(r"\w+", part.split("=")[0])[-1])
    return names


def state():
    errors = []
    plugin = (ROOT / "plugin/PluginState/include/PluginState/PluginState.h").read_text()
    bands = (ROOT / "modules/PresetsAutomation/include/PresetsAutomation/PresetsAutomation.h").read_text()

    def part(text, start, end):
        at = text.index(start)
        return text[at:text.index(end, at)]
    writer = part(plugin, "inline void writeNonLive", "inline bool sameNonLiveState") + part(plugin, "encodePluginState(double", "pluginStateByteLimit")
    same = part(plugin, "inline bool sameNonLiveState", "encodePluginState(double")
    reader = plugin[plugin.index("decodePluginState(double"):]
    band_writer = part(bands, "encodeBandState(", "decodeBandState(")
    band_reader = bands[bands.index("decodeBandState("):]
    for name, (header, left_out) in STATE.items():
        places = {"writer": band_writer, "reader": band_reader} if name == "BandConfig" else {"writer": writer, "reader": reader}
        if name not in ("BandConfig", "OutputConfig"):   # these two change live and are not part of the comparison
            places["comparison"] = same
        for member in members(header, name):
            for place, text in places.items():
                if member not in left_out and not re.search(r"\.\s*" + member + r"\b", text):
                    errors.append(f"state {name}.{member}: missing in the {place}")
    return errors


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--skin", type=Path, default=ROOT / "skin")
    options = parser.parse_args()
    spec = importlib.util.spec_from_file_location("generate_eq_skin", ROOT / "tools/generate-eq-skin.py")
    gen = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(gen)
    skin = Skin(options.skin, gen)
    errors = skin.check() + modules() + state()
    print("\n".join(errors + [f"{skin.count} skin components, {len(skin.parameters)} host parameters bound, {len(errors)} errors"]))
    return bool(errors)


if __name__ == "__main__":
    sys.exit(main())
