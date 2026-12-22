# Layout

Main, Limiter, Processing, Utility contextual views. Separate phase, character and oversampling. Gain scale is EQ correction percentage. Latency from actual engine; dither only at declared final quantization.

Follow [shared design policy](../../DesignSystem/design.md).

[Initial executable layout](../compose_tabs.py) exports primary controls and reserved visualization geometry. Contextual views and actual host binding are not implemented by this export.
