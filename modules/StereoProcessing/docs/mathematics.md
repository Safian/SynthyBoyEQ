# StereoProcessing — baseline mathematics

Stereo processes independent L/R state. Left and Right process only the chosen channel. Mid and Side encode as M=(L+R)/2, S=(L-R)/2 and decode as L=M+S, R=M-S. Only the chosen component is filtered.
