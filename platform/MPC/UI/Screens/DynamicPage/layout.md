# Layout

The shipped page is `page_dynamic` in [generate-eq-skin.py](../../../../../tools/generate-eq-skin.py). Dynamic EQ shows the band row, eight dials (Threshold, Range, Ratio, Knee, Attack, Release, SC HPF, SC LPF) and the switches of the band. Spectral Dynamics replaces the panel with its own six dials and switches.

Follow [shared design policy](../../DesignSystem/design.md).

[Initial executable layout](../compose_tabs.py) exports primary controls and reserved visualization geometry. Contextual views and actual host binding are not implemented by this export.
