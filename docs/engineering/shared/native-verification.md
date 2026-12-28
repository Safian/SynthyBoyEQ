# Native component verification

The [production skin generator](../../../tools/generate-eq-skin.py) binds `Parameter N` to the zero-based line in the [host index table](../../../platform/MPC/SDKAdapter/params.lock). The [generator tests](../../../tools/test-generate-eq-skin.py) check those indices, visibility gates, assets and layout against the pinned MpcKit. The [SDK host test](../../../platform/MPC/SDKAdapter/tests/test_choice_list_host.cpp) checks choice writes through the actual adapter.

| Catalog component | Binding in the production MPC skin |
| --- | --- |
| BandSelector | `chips_row` composes native buttons for the selected-band alias, chip page, Add and Delete. |
| ChoiceMenu | `list_popups` writes one native `MenuOverlay` per list with ten row buttons and, for longer lists, two page buttons. The rows write the shared [list keys](../../../platform/MPC/SDKAdapter/README.md#lists-indices-682-to-718), so choosing the current row closes the list too. A tick shows the current choice. |
| ContextPanel | Conditional native layout through `IndexedEnabling`, including Dynamic EQ/Spectral and Output Main/Advanced. |
| Dropdown | Native button and selected-value image/label composition. `filter_dropdown` adds the response icon. `dropdown_entry` makes the field one focus stop: the wheel steps the choice, a touch or a wheel press opens the popup of the host. |
| EnvelopeEditor | Separate envelope editor excluded. The effect uses individual Attack and Release controls. |
| Focus | Focus stops are custom components: dial cells (`dial_cell`), dropdowns and buttons (`stop`; the parts of one choice are one stop). Each shows the shared focus ring and gives the data wheel one handle (`Data`). A plain Button takes no focus, so every button stands in a stop and the wheel leaves a dial that a switch hides. The band buttons take their touches outside the stop, so the wheel stays on its dial when the band changes. On the EQ page the stops hold the selected-band handles and their faces show the numbered slots. The wheel therefore follows a band change. The adapter refuses a wheel or Q-Link edit of Q on Flat Tilt and of the tilt slope on the other types, because their dials are hidden there. |
| IconButton | PNG-backed native `Button` with the action or toggle parameter, such as Undo and bypass. |
| Indicator | Native images and values show host state, including the phase/latency status. GPU markers and live meters are separate. |
| Label | Native `Label` in text mode for captions. Its fixed Data handle allows the host to resolve the widget. |
| Meter | Native meter widget excluded. The live overlay draws the meters from audio telemetry. |
| Panel | Native inset fill and keyline with explicit bounds. |
| RotaryKnob | The imported rotary definitions bind a native knob and its visual layers to the same editable host value. `dial` places the caption and the value label under one focus cell, so a touch on any of them selects the dial. Computed auto gain, latency and applied settings use passive value labels. |
| SegmentedControl | Native radio/group buttons with a shared handle and explicit choice indices. |
| Slider | Separate slider excluded. Continuous EQ settings use dials and graph gestures. |
| TextButton | Native `Button` with artwork and/or a caption, including list rows. |
| ToggleButton | Native two-state button bound to the corresponding boolean handle. |
| ValueEditor | A press of the data wheel or a double tap on a dial opens the native `KnobOverlay` (`value_editor`) with the name and value of the focused handle. Dials around a centre value use a bipolar copy. A custom `NumericOverlay` is absent. |
| ValueLabel | Native `Label` in value mode, bound to the same parameter as the associated control. |
| XYPad | Native XY widget excluded. The MpcKit graph owns continuous two-axis input. |

Device acceptance covers touch, focus, Q-Link, sizing and clipping, automation and state changes.

For focus and encoder verification, touch each dial and dropdown and capture the focus ring and native readback before and after a confirmed hardware detent. Then change the band and each page view and confirm that the next detent never writes a control that is no longer shown. For Q-Link verification, read the saved project's cached map against the generated `Q-Links.json` and confirm that the first turn acts on the newly selected band's value. The host-side list test checks the first detent using the selected Frequency alias. `MPCQLinksHost` checks the generated targets, their names and texts, the step travel and a change of the target.

For a two-insert list test, open a list on insert 1, switch to insert 2 on the same EQ page, and return to insert 1. Check both instance identities and their readbacks. The [overlay scene test](../../../platform/MPC/SDKAdapter/tests/test_mpckit_analyzer.cpp) covers per-instance list closure and preserves another instance's list state. Use [the native automation timing procedure](../../../modules/PresetsAutomation/docs/verification.md#native-mpc-automation-timing) for timeline writes.
