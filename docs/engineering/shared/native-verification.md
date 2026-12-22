# Native component verification

The [production skin generator](../../../tools/generate-eq-skin.py) binds `Parameter N` to the zero-based line in the [host index table](../../../platform/MPC/SDKAdapter/params.lock). The [generator tests](../../../tools/test-generate-eq-skin.py) check those indices, visibility gates, assets and layout against the pinned MpcKit. The [SDK host test](../../../platform/MPC/SDKAdapter/tests/test_choice_list_host.cpp) checks choice writes through the actual adapter.

| Catalog component | Binding in the production MPC skin |
| --- | --- |
| BandSelector | `chips_row` composes native buttons for the selected-band alias, chip page, Add and Delete. |
| ChoiceMenu | `list_panels` generates in-page row buttons and a close region. An unselected row writes the underlying choice. The current row has a conditional dismiss target that clears the shared list flag directly, so reselection works when the host suppresses unchanged writes. |
| ContextPanel | Conditional native layout through `IndexedEnabling`, including Dynamic EQ/Spectral and Output Main/Advanced. |
| Dropdown | Native button and selected-value image/label composition. `filter_dropdown` adds the response icon. Choices use the same in-page lists. |
| EnvelopeEditor | Separate envelope editor excluded. The effect uses individual Attack and Release controls. |
| Focus | The host owns focus via `acceptsHWFocus` on actionable widgets. Dropdowns use the shared SynthyBoy focus ring and keep hardware focus on the choice handle. Their transparent touch opener writes the list flag without taking focus. |
| IconButton | PNG-backed native `Button` with the action or toggle parameter, such as Undo and bypass. |
| Indicator | Native images and values show host state, including the phase/latency status. GPU markers and live meters are separate. |
| Label | Native `Label` in text mode for captions. Its fixed Data handle allows the host to resolve the widget. |
| Meter | Native meter widget excluded. The live overlay draws the meters from audio telemetry. |
| Panel | Native inset fill and keyline with explicit bounds. |
| RotaryKnob | The imported rotary definitions bind a native knob and its visual layers to the same editable host value. `dial` adds a separate value label. Computed auto gain, latency and applied settings use passive value labels. |
| SegmentedControl | Native radio/group buttons with a shared handle and explicit choice indices. |
| Slider | Separate slider excluded. Continuous EQ settings use dials and graph gestures. |
| TextButton | Native `Button` with artwork and/or a caption, including list rows. |
| ToggleButton | Native two-state button bound to the corresponding boolean handle. |
| ValueEditor | A custom `NumericOverlay` is absent from the production skin. Host value entry needs device verification. |
| ValueLabel | Native `Label` in value mode, bound to the same parameter as the associated control. |
| XYPad | Native XY widget excluded. The MpcKit graph owns continuous two-axis input. |

Device acceptance covers touch, focus, Q-Link, sizing and clipping, automation and state changes.

For XL focus and encoder verification, select a dropdown and capture the focus ring and native readback before and after a confirmed hardware detent. For Q-Link verification, read the saved project's cached map against the generated `Q-Links.json` and confirm that the first turn acts on the newly selected band's value. The host-side list test checks the first detent using the selected Frequency alias. The generated maps assign the continuous band controls and leave the dropdown choices unmapped.

For a two-insert list test, open a list on insert 1, switch to insert 2 on the same EQ page, and return to insert 1. Check both instance identities and their readbacks. The [overlay scene test](../../../platform/MPC/SDKAdapter/tests/test_mpckit_analyzer.cpp) covers per-instance list closure and preserves another instance's list state. Use [the native automation timing procedure](../../../modules/PresetsAutomation/docs/verification.md#native-mpc-automation-timing) for timeline writes.
