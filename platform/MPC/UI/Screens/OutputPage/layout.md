# Layout

The shipped page is `page_output` in [generate-eq-skin.py](../../../../../tools/generate-eq-skin.py). Main: gains, Auto Gain and Polarity in one panel, the limiter with its switch at the top left in the other. Advanced: phase, character, oversampling and dither, and the parts of the delay. Gain scale is EQ correction percentage. Latency from actual engine; dither only at declared final quantization.

Follow [shared design policy](../../DesignSystem/design.md).

[Initial executable layout](../compose_tabs.py) exports primary controls and reserved visualization geometry. Contextual views and actual host binding are not implemented by this export.
