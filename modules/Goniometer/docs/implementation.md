# Implementation

[goniometerPoint](../include/Goniometer/Goniometer.h) turns one sample pair into display coordinates, using [StereoProcessing](../../StereoProcessing/README.md). An invalid pair lies in the centre. It does not scale, clip or keep points. [AnalyzerScene](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerScene.h) keeps every fourth sample pair of the last 4096 and the zoom level, and [AnalyzerModes](../../../platform/MPC/SDKAdapter/include/SDKAdapter/AnalyzerModes.h) draws them for the Analyzer and Stereo pages.
