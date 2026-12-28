# Layout

The shipped page is `page_stereo` in [generate-eq-skin.py](../../../../../tools/generate-eq-skin.py). Global: Width, Balance, Mid Gain and Side Gain in one panel; Mode, Channels and Monitor in the other. Per-Band: power, solo and duplicate of the band with the same four dials as on EQ in one panel; Routing, Split Into, Split and Split Pair in the other. Correlation is diagnostic, not guarantee.

Follow [shared design policy](../../DesignSystem/design.md).

[Initial executable layout](../compose_tabs.py) exports primary controls and reserved visualization geometry. Contextual views and actual host binding are not implemented by this export.
