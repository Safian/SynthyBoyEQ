# Implementation

[LevelMeter](../include/LevelMeter/LevelMeter.h) is one channel of a level display. It takes consecutive blocks of any size on the control thread and needs no memory of its own beyond a few numbers. `measureLevel` is the statistic of one block. `PeakBallistics` is shared with the reduction display of the limiter. [DisplayTelemetry](../../../platform/MPC/SDKAdapter/include/SDKAdapter/DisplayTelemetry.h) runs four of them: left and right before and after the EQ. True peaks are not measured here, the [Limiter](../../Limiter/README.md) does that.
