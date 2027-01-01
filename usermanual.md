# SynthyBoyEQ — User Manual

This manual describes version 0.9.1 beta. The main page images come from an MPC XL; the open list and analyzer mode views come from an MPC Key 61. Both packages hold the same pages.

## Getting started

Open SynthyBoyEQ as an insert effect on a track. Select EQ and add or select a band. Use Dynamic for level-dependent editing, Analyzer to inspect the signal, Stereo to adjust routing, and Output to compare levels and processing.

## Installation and removal

Needs MPC OS 3.10.1 or later. Tried on an MPC Key 61 (32-bit ARM) and an MPC XL (64-bit ARM), both on MPC OS 3.11.0.12. Settings and automation saved with 0.1.0 are not read by this version.

1. Back up the project before adding the effect.
2. Close the project and stop the MPC application before installing the plug-in files. Extract the package for your MPC into the drive's `VST2 Plugins` folder, keeping the complete plug-in folder together. Never write over the files while a project that uses the effect is open: the MPC then crashes and comes back with its Enhancements switched off. If your plug-ins are missing from the list, switch on Enhancements and External Plugin Support in the preferences again.
3. Enable external plug-ins in the MPC preferences if needed. Restart the MPC application and open a project copy. Add SynthyBoyEQ as a track insert and check that its five tabs open.
4. To remove the effect, close the project and stop the MPC application. Remove the complete SynthyBoyEQ plug-in folder, then restart the application. To reopen the project with the effect, reinstall the same build before opening a project copy.

### Page layout

All five pages are built the same way: a toolbar at the top, the graph below it and the controls at the bottom. EQ and Dynamic have the row of band buttons in between. The power button at the left end of the toolbar switches the whole effect on or off on every page. The right end shows the applied state and the delay that the plug-in reports to the MPC. A control that you see on more than one page, for example Phase, Routing or the solo button of a band, is the same setting everywhere.

The names in the value editor and in the automation list are full names, such as "Band 3 Frequency" or "Limiter Ceiling". Names without a band number, such as "Band Frequency", mean the selected band.

### Data wheel and cursor keys

Every dial, list and button can be selected. A frame marks the selection. Touch a control to select it, or move the frame with the cursor keys of the MPC XL: left and right walk through a row and on to the next one, up and down through the columns. The walk starts at the power button at the top left. MPC Key 61 has no cursor keys.

| Selected control | Turn the data wheel | Press the data wheel |
|---|---|---|
| Dial | Change the value | Open the large value view |
| List | Step to the next choice without opening the list | Open the list |
| Row of choices, band buttons | Step through the choices | |
| On/off button | Switch it on or off | Switch it over |
| Action button, for example Undo or Add | Nothing | Run the action |

The selection stays on its dial when you touch another band, and the wheel edits the new band.

Press the data wheel or double-tap a dial to open a large view of its value. Turn the wheel or drag up and down to change it, and press the wheel or tap to close. A double-tap inside puts a dial with 0 in the middle, such as Gain, back to 0. To get the defaults of a whole band back, hold its point in the graph and choose Reset.

Tap a list field, or press the data wheel on it, to open its list in the window of the MPC. A tick shows the current choice. Tap a row to apply it; the list closes by itself. Tap beside the list to close it without a change. Lists of more than ten choices have pages, and the arrows at the bottom turn them. To change the choice without opening the list, turn the data wheel or the Q-Link knob on the field. On MPC Key 61 the data wheel does nothing inside an open list.

![An open list on MPC Key 61](platform/MPC/UI/Screens/EQPage/k61-eq-list.png)

### Q-Link knobs

The knobs turn the dials, lists and choices of the page you see. When a page changes what it shows, for example another analyzer mode or a filter type with a slope, the knobs change with it. The places that are left turn the switches of the page: to the right is on, to the left is off. A knob is empty only when the page shows nothing more that it could turn. Action buttons, for example Undo, Add or Generate, have no knob.

On MPC Key 61 a yellow frame marks the four controls that the knobs turn now. The **Q-Link** button moves it to the next bank, and touching a control moves it to the bank of that control. The MPC XL turns all sixteen at once. The display above each knob shows the name of the control, without the band number, and a bar for its value; the MPC puts the name of the track in front of short names. The display of a knob without a control stays empty.

| Page | 1 – 4 | 5 – 8 | 9 – 12 | 13 – 16 |
|---|---|---|---|---|
| EQ | Band, Freq, Gain, Q or Tilt Slope | Filter Type, Slope (Notch, All Pass and Flat Tilt: Multi), Routing, Split Into | Phase, Linear Quality, Band On, Solo (cuts: Cut Mode) | Range, Zoom, Spectrum (zoomed: Pan), Keyboard. With ⋮: scale root, scale, Piano Snap, Keyboard |
| Dynamic EQ | Threshold, Range, Ratio, Knee | Attack, Release, SC HPF, SC LPF | Mode, Detector, Trigger, Link | Band, Dynamic On, Auto Threshold, Auto Timing |
| Spectral Dynamics | Threshold, Range, Density, Tilt | Attack, Release, From, To | Timing, FFT Size, Auto Threshold, Auto Range | Band, Spectral On, Stereo Link, Delta Listen |
| Analyzer | The dials of the mode; 4: Match Source | The lists of the mode; Waterfall: also Decay and Depth | Match: Bands, Smooth, Amount, Ref Input | Mode, Freeze, Peak Hold (other modes than Spectrum: Bypass), Match Ref |
| Stereo, Global | Width, Balance, Mid Gain, Side Gain | Mode, Monitor, Swap L / R | View, Bypass | |
| Stereo, Per-Band | Band, Freq, Gain, Q or Tilt Slope | Routing, Split Into, Split Pair, Band On | View, Bypass, Solo | |
| Output, Main | Input Gain, Output Gain, Gain Scale, Auto Gain From | Limiter: Threshold, Ceiling, Release, Lookahead | Limiter: Peak Mode, Link, On; Auto Gain | View, Delta, Polarity, Bypass |
| Output, Advanced | Phase, Linear Quality, Character, Oversampling | | Dither | View, Delta, Bypass |

A short turn moves a list or a choice by one entry, a fast turn by up to four at once.

In the Program Q-Link mode of the MPC the sixteen knobs are: Band, Freq, Gain, Q; Dynamic Threshold, Range, Attack, Release; Width, Balance, Mid Gain, Side Gain; Input Gain, Output Gain, Limiter Threshold, Limiter Ceiling.

### Troubleshooting

- If the controls appear without a graph, switch the MPC off and on again. The MPC application keeps a copy of every picture it draws and removes none until the device starts; when that space is full, the graph cannot find its page. The effect removes the copies of earlier runs when it is loaded, so this should be rare. Please [report](https://github.com/Safian/SynthyBoyEQ/issues) it if it happens.
- Press STOP to apply changes that alter the delay: phase mode and Linear Quality, spectral on/off and FFT size, character and oversampling, and switching the limiter or changing its mode or lookahead when that needs a longer delay. The state reads Pending until then. Other edits made at the same time apply at once. Check the state and the delay before resuming playback.
- The MPC effect has one stereo input pair and no external sidechain input. Dynamic EQ uses internal detection.

### Programs

The PRESET selector of the MPC lists the factory programs: Init, Vocal Clarity, Vocal De-Ess, Kick Punch, Snare Snap, Hats Clean, Bass Focus, Bass Tamer, Guitar and Keys, Bus Polish, Harshness Control, Mono Low End, Wide Air, Telephone and the eleven programs in the table below. Choosing the program that is already selected changes nothing; to return to it, use Undo or choose another one first. They are starting points: adjust the frequencies to the sound you have, and where a program has a dynamic band, set its Threshold to the level of the sound.

The programs of the table share the spectrum out between the tracks of a mix: below 100 Hz only the sub and the kick play, and every other track is cut there.

| Program | Cuts | Shapes | Dynamic bands |
|---|---|---|---|
| Sub Bass | 28 to 100 Hz, the top with 48 dB/oct; Side from 120 Hz, so the bottom is mono | | |
| Mid Bass | From 100 Hz with 48 dB/oct, where the sub ends | Growl +2 dB at 250 Hz, bite +2 dB at 1.5 kHz | Down to −4 dB at 3 kHz, where it tires the ear |
| Reese Bass | From 100 Hz with 48 dB/oct, Side from 120 Hz, soft cut at 18 kHz | Bite +2.5 dB at 1.8 kHz | Down to −4 dB at 250 Hz, against the swell of the detuned voices |
| Kick Tight | From 35 Hz | Punch +2.5 dB at 95 Hz, mud −3.5 dB at 300 Hz, click +2 dB at 3.5 kHz | |
| Ghost Kick | 85 Hz to 8 kHz | | |
| Snare Crack | From 120 Hz | Body +2 dB at 210 Hz, crack +2.5 dB at 4.5 kHz | |
| Hats Smooth | From 500 Hz | Air +1.5 dB from 11 kHz | Down to −5 dB at 6.5 kHz against harshness |
| Vocal Upfront | From 100 Hz | Clarity +2 dB at 3.2 kHz, air +2 dB from 11 kHz | Down to −3 dB at 250 Hz, and −8 dB at 6.5 kHz for the "s" |
| Pad and Lead | From 200 Hz | A pocket of −2.5 dB at 2.2 kHz for the vocal and the snare | |
| Reverb Return | 300 Hz to 8 kHz | | |
| Master Finish | From 27 Hz, Side from 110 Hz, soft cut at 19 kHz | Air +1.5 dB from 11 kHz, 1 dB more on Side | Down to −3 dB at 3 kHz |

If the sub and the mid bass come from one instrument, duplicate the track and put one of the two programs on each. In the key of your tune, move the punch of the kick so that it does not sit on the root note of the sub.

A program replaces the settings of the sound, takes effect during playback and is one step for Undo. The bypass, the output monitor, the analyzer settings, Linear Quality and Oversampling stay as they are. None of the programs adds delay; one that is chosen while a stage with delay is on switches that stage off at STOP.

The disk button beside PRESET saves all settings of the EQ under a name of your own, and the folder button loads them: double-tap the file, then press LOAD. Loading a preset is one Undo step, also during playback. A preset that was saved with side B in use goes to side B, and side A keeps its settings. The MPC does not tell the plug-in this name, so PRESET goes on showing the factory program.

## EQ

![The EQ page](platform/MPC/UI/Screens/EQPage/xl-eq.png)

Select or add a band, choose its filter shape and adjust it; use graph and contextual settings to inspect the result.

Add, Duplicate and Split use the first band that still has its factory settings. A band that you changed stays in use even when it is switched off. When no band is free, these buttons do nothing. Delete sets the selected band back to its factory settings and frees it.

With Multi on, touch bands in the graph to add them to the group, and tap a member to take it out. Dragging a member moves the whole group by the same interval and gain. When one member reaches a limit, the whole group stops there, so the distances never change. Choosing a band in the row below the graph selects it without adding it. Undo and Redo keep the group.

**Range** is the smallest range of the graph. When a band or the curve would leave it, the graph opens by itself, and it goes back when everything fits again. It does not move while your finger is on the graph. The Fit button beside Zoom puts everything back at once: Range ±12 dB, or wider if the bands need it, and the whole spectrum.

In the graph, drag a point to change frequency and gain, and the Q handle beside it to change Q. The amber handle of a dynamic band sets its Range. Double-tap an empty place to add a bell there, or hold an empty place on the spectrum for half a second (Spectrum Grab) to add a bell at the nearest peak that stands out of the spectrum. Small ripples beside it do not count. Hold a point for half a second and let go to open its menu: on or off, dynamic on or off, Reset, and move to another slot.

With Sketch on, draw the curve you want with one finger. Up to eight free bands are set so that the result follows your line; bands that are in use stay as they are and are taken into account. The graph shows how many bands are free. When there is none, reset a band first.

On a cut or shelf, Q sets the resonance at the corner: 0.71 is flat, more gives a bump. It has no effect at 6 dB/oct and with Brickwall. Slope applies to Bell, Low Shelf, High Shelf, Low Cut, High Cut, Band Pass and Tilt Shelf (6 or 12 dB/oct steps in IIR modes, 3 dB/oct grid in Linear Phase; there a band with Dynamic on runs at the nearest 6 or 12 dB/oct step); Brickwall belongs to Low Cut and High Cut only, and Notch, All Pass and Flat Tilt show a note in that place. The ⋮ button shows Snap with its scale instead of the zoom controls.

Two cuts add up; neither switches the other off. When a steep cut has already taken away the range in which the selected band works, the box at the top left of the graph says so, for example "Little effect: Band 3 cuts here". The band stays on and keeps running: the note is only there to help you find bands you can do without. It counts the level of this track. A band without Linear Phase also shifts the phase a little outside its range, which can matter when the track plays together with another one in the same range, such as kick and sub, so listen before you switch it off. Bands at 0 dB and dynamic bands get no note.

Only active stages add delay: with the default settings it is 0 ms. The limiter adds its lookahead, and in True Peak mode also the True Peak filter. Linear Phase, Natural Phase, the spectral stage and oversampled character add to it. The delay never changes during playback. If you switch the limiter on while playing, it shows Pending and starts to work after STOP. The same goes for phase mode, taps, Spectral on and FFT, character and oversampling. The output fades out and in for a moment at the change. The Output page lists the parts.

**The MPC does not make up for the delay of an effect.** A track with a delay of 139 ms plays 139 ms after the other tracks (measured on Key 61, MPC OS 3.11.0.12). So:

- On a single track that plays with others, stay with Zero Latency, or with Natural Phase and its 1.5 ms.
- Use Linear Phase and Spectral Dynamics where everything passes through the same effect, such as the main output, or on a track that plays alone.
- To compare with and without the EQ, use its own power button at the top left: it keeps the delay, so the timing stays. The ON button of the MPC takes the delay away as well, and the track jumps in time.

The phase modes:

- **Zero Latency** adds no delay. The filters shift the phase as analog ones do, except near the top of the range.
- **Natural Phase** follows the analog curve in level and phase up to the top, for 1.5 ms of delay. It needs no quality setting.
- **Linear Phase** does not shift the phase at all, but strong boosts and steep cuts can be heard slightly before the sound. Linear Quality chooses the length of the filter:

| Linear Quality | Delay at 44.1 kHz | Bell at 30 Hz, Q 1, +12 dB gives |
|---|---|---|
| Low (1023) | 12 ms | +6 dB |
| Medium (4095) | 46 ms | +10 dB |
| High (8191) | 93 ms | +11 dB |
| Very High (16383) | 186 ms | +12 dB |

A short filter cannot follow a narrow bass band. The white curve shows what you get, and the curve of the band shows what is set. When they differ, choose a longer filter or Natural Phase.

A and B each keep their own phase mode, spectral, character and oversampling settings, and Undo brings them back too. To compare two phase modes, press STOP after switching between A and B.

Undo treats changes to the same control that follow each other within half a second as one step, so one turn of a dial is one step. Undo and Redo change only what that step changed, and leave alone what automation has moved since. Automation adds no steps, its values stay when you undo something else, and both sides of A/B follow it. During playback the plug-in counts a change as yours when it comes from a finger on the screen, a Q-Link, a list or the data wheel on a dial of the selected band. The data wheel on another dial cannot be told from automation while the sequence plays, so turn it with a finger or a Q-Link if you want to undo it.

With MPC automation in Write mode, turning a dial or Q-Link, choosing from a list and dragging in the graph are recorded for the band you edit. Undo, Redo, A/B and EQ Match are not recorded. Settings that change the delay, such as Phase Mode, Oversampling, the FFT size or the limiter's Lookahead, take effect at STOP and cannot be automated. A lane belongs to the band number: if you move a band to another slot, its lanes stay on the old number.

[Screen documentation](platform/MPC/UI/Screens/EQPage/README.md) · [Revised concept](platform/MPC/UI/Screens/EQPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/EQPage/bindings.md)

### Related modules

- [ParametricEQ](modules/ParametricEQ/README.md)
- [FractionalSlope](modules/FractionalSlope/README.md)
- [StereoProcessing](modules/StereoProcessing/README.md)
- [Interaction](modules/Interaction/README.md)
- [PresetsAutomation](modules/PresetsAutomation/README.md)
- [BellFilter](modules/BellFilter/README.md)
- [LowShelfFilter](modules/LowShelfFilter/README.md)
- [HighShelfFilter](modules/HighShelfFilter/README.md)
- [LowCutFilter](modules/LowCutFilter/README.md)
- [HighCutFilter](modules/HighCutFilter/README.md)
- [NotchFilter](modules/NotchFilter/README.md)
- [BandPassFilter](modules/BandPassFilter/README.md)
- [TiltShelfFilter](modules/TiltShelfFilter/README.md)
- [FlatTiltFilter](modules/FlatTiltFilter/README.md)
- [AllPassFilter](modules/AllPassFilter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Dynamic

![The Dynamic page](platform/MPC/UI/Screens/DynamicPage/xl-dynamic.png)

Select a band, switch between dynamic and spectral editing, and access advanced and sidechain settings when needed.

Dynamic EQ works on the selected band. Threshold sets the level at which it starts, and Range sets how far it may go: a negative Range lowers the band, a positive one raises it, and at 0 dB nothing changes. Range moves the band's own Gain and keeps its shape at every Slope, so a band with Gain +6 dB and Range -6 dB is flat when it is fully down. Bell, Low Shelf, High Shelf and Tilt Shelf have dynamics; for the other types the page says so. Mode sets the side of the threshold it works on. Above reacts to loud signals: a negative Range compresses them, a positive one expands them. Below reacts to quiet signals: a negative Range expands downwards, like a gate, and a positive one lifts them. Attack and Release are the times in which the gain moves, however far the level is over the threshold. The Attack, Release and Ratio dials give the most travel to short times and low ratios. The detector follows the peaks or the RMS level of the last 10 ms; a sine reads 3 dB lower with RMS. The amber handle in the graph is the same Range. The column beside the meters shows the gain at this moment. It is marked GR while Range lowers the band and UP while it raises it.

With Trigger on Linked the detector hears the band's own frequencies, with Free it hears the whole signal. SC HPF and SC LPF narrow what it hears, both over the whole range from 20 Hz to 20 kHz, and Listen, the headphones button, plays it. Listen needs a band with Dynamic on and switches itself off otherwise. Link sets how much the louder channel pulls the other on Stereo bands (0 % moves Left and Right independently; 100 % links them). Auto Threshold follows the level of the signal and leaves the Threshold dial unused. It starts once the level has settled and ignores silence and short pauses. Auto Timing adapts the set Attack and Release: a sudden rise is caught faster, a short hit recovers with the set Release and a sustained level up to four times slower.

Spectral Dynamics works on the whole signal in narrow steps and is independent of the selected band. It turns down what sticks out, such as a ringing note or harsh sibilance. Switching it on or choosing another FFT size changes the delay, so it takes effect when you press STOP. Until then the page shows Pending. Switching it off works at once, and its delay goes away at STOP.

Auto Threshold is on by default: each frequency is compared with its surroundings at the same moment, so it works at any level and Threshold sets nothing. Switch it off to use a fixed Threshold, the pink line on the scale of the spectrum. Range is the most a frequency may be turned down, Density widens each cut without making it deeper. From and To limit the frequencies it works on; the graph darkens the rest. The headphones button is Delta: you hear only what is taken out. Delta is not saved with the project.

[Screen documentation](platform/MPC/UI/Screens/DynamicPage/README.md) · [Revised concept](platform/MPC/UI/Screens/DynamicPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/DynamicPage/bindings.md)

### Related modules

- [DynamicEQ](modules/DynamicEQ/README.md)
- [DynamicsGainComputer](modules/DynamicsGainComputer/README.md)
- [EnvelopeFollower](modules/EnvelopeFollower/README.md)
- [SidechainDetector](modules/SidechainDetector/README.md)
- [SpectralDynamics](modules/SpectralDynamics/README.md)
- [LevelMeter](modules/LevelMeter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)

## Analyzer

![The Analyzer page](platform/MPC/UI/Screens/AnalyzerPage/xl-analyzer.png)

Choose the analysis view and signal source. Inspect the plot, capture a Match reference and compare traces within the same instance. 
EQ Match brings the tone of your sound closer to a reference. Play your sound, press Match Source to start the recording and press it again to stop. Do the same with Match Ref while the reference plays, then press Generate and Apply. The line at the top right of the plot shows what has been recorded and what comes next. Each recording needs at least one second of sound; silence is skipped. Match compares tone, not loudness: a level difference between the two recordings is left out. It works from 30 Hz to 16 kHz and corrects by at most 12 dB.
 The goniometer draws left to the upper left, right to the upper right and mono upright. It magnifies quiet signals and prints the factor.

Spectrum, RTA, Spectrogram and Waterfall show both channels: at each frequency the louder one counts. A full-scale sine reads 0 dB in Spectrum and RTA. Tilt turns the Spectrum view around 1 kHz, also behind the graphs of the EQ, Dynamic and Output pages, so that a balanced mix looks about level. The default is 4.5 dB/oct; set 0 to read true levels. A larger FFT Size separates low notes better; with a small one, tones in the bass can read up to 3 dB low in RTA. The dB scale of Waterfall is the scale of the front row. RTA, Spectrogram, Waterfall and Stereo Frequency ignore Tilt.

| Analyzer mode | Picture |
|---|---|
| RTA | ![RTA](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-rta.png) |
| Spectrogram | ![Spectrogram](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-spectrogram.png) |
| Waterfall | ![Waterfall](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-waterfall.png) |
| Goniometer | ![Goniometer](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-goniometer.png) |
| Stereo Frequency | ![Stereo Frequency](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-stereo-frequency.png) |
| Waveform | ![Waveform](platform/MPC/UI/Screens/AnalyzerPage/k61-analyzer-waveform.png) |

[Screen documentation](platform/MPC/UI/Screens/AnalyzerPage/README.md) · [Revised concept](platform/MPC/UI/Screens/AnalyzerPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/AnalyzerPage/bindings.md)

### Related modules

- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [RTAAnalyzer](modules/RTAAnalyzer/README.md)
- [SpectrogramAnalyzer](modules/SpectrogramAnalyzer/README.md)
- [WaterfallAnalyzer](modules/WaterfallAnalyzer/README.md)
- [StereoAnalyzer](modules/StereoAnalyzer/README.md)
- [EQMatch](modules/EQMatch/README.md)
- [InstanceManagement](modules/InstanceManagement/README.md)
- [Interaction](modules/Interaction/README.md)
- [FFT](modules/FFT/README.md)
- [PhaseCorrelation](modules/PhaseCorrelation/README.md)
- [Goniometer](modules/Goniometer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Stereo

![The Stereo page](platform/MPC/UI/Screens/StereoPage/xl-stereo.png)

Choose global or per-band view; inspect channel data, adjust width or routing, and monitor the result. MID and SIDE show the RMS level after the EQ; M:S shows how their energy is shared.

[Screen documentation](platform/MPC/UI/Screens/StereoPage/README.md) · [Revised concept](platform/MPC/UI/Screens/StereoPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/StereoPage/bindings.md)

### Related modules

- [StereoWidth](modules/StereoWidth/README.md)
- [StereoBalance](modules/StereoBalance/README.md)
- [StereoProcessing](modules/StereoProcessing/README.md)
- [StereoAnalyzer](modules/StereoAnalyzer/README.md)
- [PhaseCorrelation](modules/PhaseCorrelation/README.md)
- [Goniometer](modules/Goniometer/README.md)
- [LevelMeter](modules/LevelMeter/README.md)

## Output

![The Output page](platform/MPC/UI/Screens/OutputPage/xl-output.png)

Compare input and output levels, adjust gain, and switch the limiter on with the button in the corner of its panel. Delta on the Output toolbar lets you listen to the whole-EQ difference signal (wet minus dry; not saved with the project). Undo, Redo and A/B leave Delta as it is. Advanced holds phase, character, oversampling and dither, and lists the total delay in samples and milliseconds with its parts. Oversampling is 2x by default. It belongs to the character: with Clean there is nothing to oversample, and it adds no delay. Auto Gain From sets how Auto Gain finds its value: from the EQ curve, or from the loudness measured directly before and after the filters. Dither pauses after 0.7 s of silence and is back with the next sound. Balance is on the Stereo page. In the meters of every page the bright bar is the RMS level, the dim part above it the peak, and the line the held peak. A red cap means that the channel reached 0 dBFS. The Output page also prints the highest peak and the deepest limiter reduction. Tap the meters to clear them; starting playback clears them as well.

Independent measurements verified the −6 dBTP True Peak ceiling at 44.1, 48 and 96 kHz with dither off and with 16-bit and 24-bit dither. [Limiter verification](modules/Limiter/docs/verification.md#independent-post-dither-true-peak-check)

[Screen documentation](platform/MPC/UI/Screens/OutputPage/README.md) · [Revised concept](platform/MPC/UI/Screens/OutputPage/references/revised.png) · [Control bindings](platform/MPC/UI/Screens/OutputPage/bindings.md)

### Related modules

- [OutputProcessing](modules/OutputProcessing/README.md)
- [ParametricEQ](modules/ParametricEQ/README.md)
- [AutoGain](modules/AutoGain/README.md)
- [Limiter](modules/Limiter/README.md)
- [PhaseProcessing](modules/PhaseProcessing/README.md)
- [CharacterProcessing](modules/CharacterProcessing/README.md)
- [Oversampling](modules/Oversampling/README.md)
- [Dither](modules/Dither/README.md)
- [LevelMeter](modules/LevelMeter/README.md)
- [SpectrumAnalyzer](modules/SpectrumAnalyzer/README.md)
- [LoudnessMeter](modules/LoudnessMeter/README.md)
- [LookaheadBuffer](modules/LookaheadBuffer/README.md)

## Internal DSP and shared infrastructure

[All module documentation](modules/README.md) · [Plugin components](plugin/README.md) · [MPC UI](platform/MPC/UI/README.md)

For host processing, analyzer transport and managed preset APIs, see [EQEngine](plugin/EQEngine/README.md), [SignalChain](plugin/SignalChain/README.md), [PluginState](plugin/PluginState/README.md) and [PresetManager](plugin/PresetManager/README.md).

## Host development workflow

The [PresetManager](plugin/PresetManager/README.md) is the authoritative control-side entry point for audition, live editing and compatible preset recall. The [EQEngine](plugin/EQEngine/README.md) owns analysis scheduling and aligned comparisons. See [EQMatch](modules/EQMatch/README.md) for file reference capture. These are host development APIs, not released MPC controls.

For the current host development contracts, see [automation and analyzer transport](plugin/EQEngine/docs/implementation.md), [live preset recall](plugin/PresetManager/docs/implementation.md), and [offline reference import](modules/EQMatch/docs/implementation.md). The host adapter must expose and verify these before they are presented as MPC features.
