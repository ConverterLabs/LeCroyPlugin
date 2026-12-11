# LeCroy device profiles

Use [HDO4000Plugin.LAdev](HDO4000Plugin.LAdev) for an HDO4000(A) with four analog inputs (C1–C4), or [HDO8000Plugin.LAdev](HDO8000Plugin.LAdev) for an HDO8000(A) with eight (C1–C8).

Set `<Connection IP="…"/>` to the oscilloscope's address, enable **TCP/IP (VICP)** on the scope, and load the profile in LabAnalyser. The plugin connects on port **1861** without NI-VISA. `DeviceName` is the prefix LabAnalyser adds to the IDs below; changing it can break existing bindings.

## What the settings do

| Setting IDs | What they control |
| --- | --- |
| `Acquisition::MemorySize`, `SamplePoints` | Actual record length (read-only) and configured maximum sample count, respectively. |
| `Acquisition::Horizontal::*` | `Timebase` sets time per division. `TriggerDelay` moves the trigger relative to the record; `TriggerDelayOrigin` sets its reference position. `ZeroDelay` resets the delay. `Duration`, `TimePerPoint`, `SampleRate`, and `Units` report acquisition timing and units. |
| `Acquisition::Horizontal::Maximize`, `Mode`, `Segments`, `SequenceTimeout*` | Choose fixed sample rate or maximum memory, select the acquisition mode, set the segment count, and configure or enable the sequence timeout. The plugin plots single-sweep waveforms, not Sequence or RIS waveforms. |
| `Acquisition::AutoSetup`, `ClearSweeps` | Automatically set up the scope or clear accumulated acquisition sweeps. |
| `Channel::Cn::State`, `Invert`, `Scale`, `Offset`, `VariableGain` | Show or hide the trace, invert it, adjust volts per division and vertical offset, or enable fine vertical gain. The plugin only downloads waveforms for channels with `State` enabled. |
| `Channel::Cn::Coupling`, `Bandwidth`, `ProbeAttenuation`, `Deskew`, `Overload` | Select input coupling and impedance, limit bandwidth, set the probe attenuation factor, compensate for channel timing skew, or read the overload indicator. |
| `Channel::Cn::AverageSweeps`, `EnhancedResolution`, `Interpolation` | Set the number of sweeps to average, select resolution enhancement, or choose interpolation between samples. |
| `Channel::Cn::ShowLastTrace`, `ShowLabels`, `Persistence*` | Show the most recent trace or its labels, and control trace persistence, 3D and monochrome display, saturation, and whether dots are joined. |
| `Channel::Cn::ClearSweeps`, `FindScale`, `ToggleHorizontalScale`, `ToggleVerticalScale`, `MoveTraceToFront`, `RemoveAlias` | One-shot channel actions: clear accumulated sweeps, find a suitable scale, toggle horizontal or vertical scaling, bring the trace forward, or remove its alias. |
| `Trigger::Mode`, `Channel`, `Cn::Level`, `Edge::Level` | Select Auto, Normal, Single, or Stopped mode; choose the edge trigger source; or set a per-channel or edge-trigger threshold. |
| `Trigger::Holdoff::*`, `Ready`, `FindLevel`, `Force` | Configure the delay or event count before rearming, read whether the trigger is ready, automatically find a level, or force a trigger. |
| `Display::GridMode`, `Persistence`, `ClearSweeps` | Set the grid layout, keep previous traces visible, or clear accumulated display sweeps. |
| `Cursors::Visible`, `Type`, `X1`/`X2`, `Y1`/`Y2` | Show the cursors, choose their type, and set their horizontal and vertical positions. |
| `Measure::Visible`, `Statistics`, `Histograms`, `ClearStatistics` | Show the measurement table, statistics, or histograms, or clear accumulated statistics. |

In the table, `Cn` means an analog channel such as `C1`. When several IDs share a prefix, it is shown only once.

## Example: Set up channel C1

Load the HDO4000 profile and wait for the scope to connect. Set these values in LabAnalyser (for the HDO8000 profile, replace the `LeCroyI` prefix with `LeCroy8`):

| LabAnalyser ID | Value | Effect |
| --- | --- | --- |
| `LeCroyI::Channel::C1::State` | `true` | Show C1 and allow the plugin to download its waveform. |
| `LeCroyI::Channel::C1::Scale` | `0.5` | Set the vertical scale to 500 mV/div. |
| `LeCroyI::Channel::C1::Offset` | `0` | Set the vertical offset to 0 V, if supported. |
| `LeCroyI::Channel::C1::Coupling` | `DC1M` | Use DC coupling with 1 MΩ input impedance, if supported. |

If you also want to trigger on this signal, set `LeCroyI::Trigger::Channel` to `C1` and `LeCroyI::Trigger::C1::Level` to a voltage the signal crosses. Selecting C1 as the trigger source does not enable its trace.

## How to read an entry

- `ID` is the LabAnalyser name, `Command` is the oscilloscope's MAUI Automation path, and `DataType` controls how values are interpreted. A `GuiSelection` entry lists its choices in `Selection` elements.
- No `Flag` means read/write; `Flag="r"` means read-only. `Flag="a"` is a momentary action: send `true` to run it once. Actions are not polled or run on load.
- If the scope reports an `Optional="true"` setting as unsupported on startup, the plugin skips reads and writes for it. Its LabAnalyser symbol remains visible. Available settings and choices depend on the exact model, firmware, and installed options.
