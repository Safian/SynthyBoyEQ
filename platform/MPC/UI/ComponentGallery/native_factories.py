"""Unbound gallery definitions using existing SynthyBoy native factories."""
def build_fragments(assets, values):
    from components.native.level.level import stacked_dial_definition
    from components.native.button.button import action_button, action_art, in_slot, button, entry
    from components.native.selector.selector import dropdown_definition, passive_layer
    from components.native.meter.meter import write_meter_assets, build_meter_block_definition
    from components.native.radio_grid.radio_grid import create_segmented_radio_button_group
    from components.native.panel.panel import panel_definitions
    from components.native.name_value.name_value import _label_component
    from components.style import argb, size, focus_ring_data

    d, w, h, c = (values[k] for k in ("dialDiameter", "controlWidth", "controlHeight", "captionHeight"))
    result = {}
    for key, polarity in (("dial", "UniPolar"), ("bipolar", "BiPolar")):
        result[key] = stacked_dial_definition(assets, (max(w, d), d + 2*c),
                                             diameter=d, caption_height=c, polarity=polarity)
    result["selector"] = dropdown_definition(w, h, actions=[], skins_dir=assets)
    result["action"] = passive_layer([action_button(assets, "Gallery action", (0, 0, w, h), "Data", text="Action")])
    result["icon"] = passive_layer([action_button(assets, "Gallery icon", (0, 0, h, h), "Data", icon="power")])
    for active, look in ((False, "flat"), (True, "active")):
        face = action_art(text="On", look=look)
        filename = "gallery_toggle_" + str(int(active)) + ".png"
        in_slot(face, (w, h)).save(assets / filename)
    result["toggle"] = passive_layer([button("Toggle", (0, 0, w, h), "gallery_toggle_1.png", "gallery_toggle_0.png")])
    result["segments"] = passive_layer(create_segmented_radio_button_group(
        "Gallery mode", (0, 0, 2*w, h), ["A", "B"], "Data", assets))
    result["label"] = passive_layer([_label_component("Caption", "Name", "Caption", (0, 0, w, h),
                                                       size("font.caption"), argb("text.caption"),
                                                       "horizontallyCentred verticallyCentred")])
    result["value"] = passive_layer([_label_component("Value", "Value", "Data", (0, 0, w, h),
                                                       size("font.value"), argb("text.value"),
                                                       "horizontallyCentred verticallyCentred")])
    result["focus"] = passive_layer([entry("Focus", "Focus", focus_ring_data(), (0, 0, w, h), focus="No")])
    write_meter_assets(assets)
    result["meter"] = build_meter_block_definition("Gallery meter", width=values["meterWidth"],
                                                   height=values["meterHeight"], with_clip=False)
    result.update(panel_definitions([("panel", (2*w, 2*h), "Gallery", None)]))
    return result
