# DynamicEQ parameters

[Parameter contract](../parameters.json). The signed range and slow control reference are owned here. Detector and gain settings follow the public dependency contracts. `staticGainDb` (dB, −30…30, default 0) is not a control: it is the gain of the static filter in front after Gain Scale, filled from the band of the slot by `behindBand`. The [engine](../../../plugin/EQEngine/README.md) does that for every live transaction and the state loader for every rebuild; it is not saved. Live changes require a prepared path.
