# EQPage

Concept references (not final UI):

![Original concept](references/original.png)

[Revised concept / montage](references/revised.png)

- [Layout](layout.md)
- [Bindings](bindings.md)
- [Interaction](interaction.md)
- [Verification](../../../../../docs/engineering/shared/screen-verification.md)
- [Designer handoff](../../../../../docs/engineering/shared/designer-handoff.md)
- [Tasks](../../../../../TODO.md)

## UI components
- [EQCurveDisplay](../../Components/GPU/EQCurveDisplay/README.md)
- [SpectrumDisplay](../../Components/GPU/SpectrumDisplay/README.md)
- [RotaryKnob](../../Components/Native/RotaryKnob/README.md)
- [BandSelector](../../Components/Native/BandSelector/README.md)
- [Dropdown](../../Components/Native/Dropdown/README.md)
- [ToggleButton](../../Components/Native/ToggleButton/README.md)
- [ChoiceMenu](../../Components/Native/ChoiceMenu/README.md)
- [Meter](../../Components/Native/Meter/README.md)

## DSP dependencies
- [ParametricEQ](../../../../../modules/ParametricEQ/README.md)
- [FractionalSlope](../../../../../modules/FractionalSlope/README.md)
- [StereoProcessing](../../../../../modules/StereoProcessing/README.md)
- [Interaction](../../../../../modules/Interaction/README.md)
- [PresetsAutomation](../../../../../modules/PresetsAutomation/README.md)
- [BellFilter](../../../../../modules/BellFilter/README.md)
- [LowShelfFilter](../../../../../modules/LowShelfFilter/README.md)
- [HighShelfFilter](../../../../../modules/HighShelfFilter/README.md)
- [LowCutFilter](../../../../../modules/LowCutFilter/README.md)
- [HighCutFilter](../../../../../modules/HighCutFilter/README.md)
- [NotchFilter](../../../../../modules/NotchFilter/README.md)
- [BandPassFilter](../../../../../modules/BandPassFilter/README.md)
- [TiltShelfFilter](../../../../../modules/TiltShelfFilter/README.md)
- [FlatTiltFilter](../../../../../modules/FlatTiltFilter/README.md)
- [AllPassFilter](../../../../../modules/AllPassFilter/README.md)
- [SpectrumAnalyzer](../../../../../modules/SpectrumAnalyzer/README.md)
- [LevelMeter](../../../../../modules/LevelMeter/README.md)

## Composition prototype

[Composer](compose.py) · [Contract tests](test_compose.py). Run after [native gallery generation](../../ComponentGallery/README.md):

```sh
python3 platform/MPC/UI/Screens/EQPage/compose.py /tmp/eq-native-gallery/fragments.json /tmp/eq-page.json
python3 -m unittest discover -s platform/MPC/UI/Screens/EQPage -p 'test_*.py'
```

The output is an unbound screen composition, not a deployable skin. No actual screen capture is available yet.
