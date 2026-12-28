# EnvelopeFollower parameter contract

The [control definitions](../parameters.json) supply the timing defaults and adaptive constants through CMake. The caller validates UI ranges before preparing the detector. Zero time follows the input immediately; in RMS mode that is the windowed reading (`rmsWindowMs`, fixed, not a control). Reconfiguration keeps history within a detector mode and clears it when switching between peak and RMS.
