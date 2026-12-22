# OutputProcessing functionality

Input/output gain, EQ gain scaling, global bypass, polarity and shared [stereo balance](../../StereoBalance/README.md). Delegate compensation, limiting, quantization and metering to declared modules. Gain Scale is delegated to [ParametricEQ](../../ParametricEQ/README.md).

See [parameter contract](parameters.md), [implementation](implementation.md) and [verification](verification.md).

Monitor (`OutputConfig::monitor`, `OutputMonitor`): the final output after limiter, dither and bypass is replaced on both channels by Left, Right, Mid (`(L+R)/2`) or Side (`(L-R)/2`); the change is smoothed like every other output target. It is an audition aid and is not serialized in the plugin state.
