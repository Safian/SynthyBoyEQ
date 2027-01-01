# Visual policy

Use the native MPC header and exactly EQ, DYNAMIC, ANALYZER, STEREO, OUTPUT system tabs. Preserve spacious graphs, touch targets and context-sensitive controls; prefer four primary rotary parameters when practical. Never duplicate controls in one view; hide inapplicable parameters; use contextual menus. Existing screenshots are non-normative visual concepts, not final pixel specifications. Replace with actual implementation captures after verification.

## Spacing scale

Implemented by the constants in [generate-eq-skin.py](../../../../tools/generate-eq-skin.py) and checked by `test_one_spacing_scale` and `test_buttons_share_one_height` in [test-generate-eq-skin.py](../../../../tools/test-generate-eq-skin.py). All values are pixels of the 1280 x 628 tab area.

| Constant | Size | Used for |
|---|---|---|
| `SEGMENT` | 4 | the parts of one choice, for example L / R and M / S |
| `PAIR` | 8 | buttons that belong together |
| `EDGE` | 12 | screen edge, block to block, panel edge to content, field to field |
| `GROUP` | 24 | one group of controls to the next |
| `CONTROL` | 40 | height of every button and list |
| `CAPTION` | 22 | caption line above a control |

- Every page has the same blocks: toolbar (y 12 to 52), graph from y 64, controls (y 456 to 616). EQ and DYNAMIC have the band row (y 404 to 444) between graph and controls. The power button is always at the left end of the toolbar, the applied state and the delay at the right end.
- Two captioned rows, one dial and a column of three icon buttons have the same height of 136, so every panel starts and ends on the same lines.
- Two to five choices are a row of buttons, more are a list. Every list opens in the popup of the MPC, never in the page. A dial keeps its caption above and its value below.
- A panel reads from the left: icon buttons, dials, then lists and choices column by column.
- A parameter that appears on several pages has the same caption, the same kind of control and the same host parameter (`test_repeated_controls_are_the_same_parameter`). Balance is on STEREO only.
- Every host parameter has a full name of its own, at most 31 characters: "Band 3 Dynamic Attack", not "D3 Att" (`test_host_params.cpp`).

## Q-Links and cursor

Modelled on SynthyBoy. The assignment stands once, in `QLINKS` and `QLINK_AREAS` of the generator; the [manual](../../../../usermanual.md#q-link-knobs) shows it to the player. How the knobs change their target: [Q-Links](../../SDKAdapter/README.md#q-links-and-page-views-indices-719-to-802).

- Bank 1 holds the first four dials from the left, banks 2 and 3 what follows, bank 4 the row above the panel or a choice that is left over. Inside a bank the knobs go from the left, and down a column of two fields. A target is always visible on the page; only Pan (the graph itself) and the band number in the toolbar have no control of their own.
- The Q-Links are always fully used while the screen has something to adjust. So the places that are left hold the switches and view choices of the same page (`QLINK_GUESTS`); they may stand outside the area of their bank. A knob is empty only when every value control on the screen has one. Actions have no knob.
- The frame of a bank starts at least 8 px above the panel's edge and in the gap left of its first control, because the host draws a Q mark of 38 px (`Q_MARK`, measured on MPC Key 61) in its top left corner. It never crosses the overlay page. The full-screen graph switches the frame off (`qLinkFrameOff`). The host looks at that switch only when the focus moves, so the frame also ends with the panel, where the full-screen graph covers it.
- Every control is a stop of the cursor, and the parts of one choice are one stop. The host sorts the stops by their tops and takes tops up to about 40 px apart as one row, so the tops of a page are equal or at least 48 px apart: 12, 404 and in the panel 468, 516, 564. A field of the upper row therefore starts at its caption. The first stop is the power button at the top left.

Checked by `test_qlinks_turn_what_stands_in_their_bank`, `test_bank_areas_are_clear` and `test_cursor_starts_at_the_top_left`. `preview-eq-skin.py --banks` draws the areas, the targets and the order of the stops.

Sources: the MPC SDK `ui-guide.md` (dials in the order of the Q-Links, a section's switch beside its dials, buttons for few choices and lists for many), [Android touch targets](https://support.google.com/accessibility/android/answer/7101858) (space between targets; its recommended 48 dp size is not reached by the 40 px height), [Atlassian spacing](https://atlassian.design/foundations/spacing) (an 8 px scale), and [Pro-Q 4 overview](https://www.fabfilter.com/help/pro-q/using/overview) (band controls below the graph, global controls in one bar).
