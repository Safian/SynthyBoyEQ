# CharacterProcessing — functional specification

Status: see [manifest](../module.json). UI location: Output.

## Purpose and behavior
Clean, subtle and warm character: odd harmonics only, no emulation of a device.

## Targets

An a choice of this project; the [test](../tests/test.cpp) checks the first two.

- Warm reaches 3 % third harmonic at 1 kHz between −6 and −5 dBFS peak. 3 % is the customary [maximum output level of analog tape](https://www.sweetwater.com/insync/maximum-output-level-mol/), so peaks near full scale sound driven and normal levels stay clean (0.1 % at −20 dBFS).
- Subtle stays below 1 % up to full scale.
- Quiet sound keeps its level: the slope at zero is one in every mode. At 0.9 peak a sine falls by 0.2 dB in Subtle and 2.0 dB in Warm. Measured Auto Gain makes up for it where that matters.
- A change between Subtle and Warm fades; there is no step.

## Contract
Controls listed above are intended, not released. Define units, valid ranges, defaults, reset, invalid-input behavior, automation and bypass where applicable before coding. Internal modules expose an API rather than a user control. Host-dependent functions require capability validation; unavailable controls must be disabled and documented.

## Acceptance focus
Compare waveshapers and oversampling; THD and alias tests; no proprietary emulation claim.

[Mathematics](mathematics.md) · [Implementation](implementation.md) · [Verification](verification.md)

## Implemented subset

See [implementation](implementation.md) for the current host API and limitations.
