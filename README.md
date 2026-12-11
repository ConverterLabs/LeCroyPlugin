# LeCroyPlugin
LabAnalyser plugin for controlling a LeCroy oscilloscope and displaying its data.

1. On the oscilloscope, select **TCP/IP (VICP)** under **Utilities → Utilities Setup → Remote**.
2. Make sure the LabAnalyser PC can reach the oscilloscope on TCP port **1861**.
3. Place `LeCroyPlugin.dll` next to LabAnalyser and set the oscilloscope address in the `<Connection IP="…"/>` entry of the device file.

The plugin uses LabAnalyser's Qt Network runtime. Neither NI-VISA nor the LeCroy
VICP Passport is required to build or run it. Existing `.LAdev` files still work:
keep the legacy `<Visa>` section, which contains the scope commands, not driver settings.

## Device profiles

- [HDO4000(A), 4 analog inputs](ExamplePluginFiles/HDO4000Plugin.LAdev) retains the original device name and symbol IDs.
- [HDO8000(A), 8 analog inputs](ExamplePluginFiles/HDO8000Plugin.LAdev) includes C1–C8 and uses a placeholder IP; replace it with the scope's address.

The profiles cover documented acquisition, channel, trigger, display, cursor and
measurement settings and selected actions. They are not exhaustive across firmware, hardware and licensed
options. Use the connected instrument's MAUI Browser as the source for exact
Automation paths and enum values. The manufacturer's
[model comparison](https://cdn.teledynelecroy.com/files/pdf/hdo8000a-oscilloscopes-datasheet.pdf#page=3)
and [Automation reference](https://cdn.teledynelecroy.com/files/manuals/maui-remote-control-and-automation-manual.pdf#page=97)
document the channel counts and model-specific differences.

`Optional="true"` excludes a setting from polling and writes if the oscilloscope
reports it as unsupported at startup. Its LabAnalyser symbol remains available for
existing bindings. `Flag="a"` defines a boolean momentary action: only a true
message executes it. Keeping these entries separate from polled settings avoids
executing actions during device discovery.

Protocol reference: [Teledyne LeCroy MAUI Remote Control and Automation Manual](https://cdn.teledynelecroy.com/files/manuals/maui-remote-control-and-automation-manual.pdf#page=17).

The waveform reader supports the primary BYTE/WORD sample array of single-sweep analog
acquisitions in either byte order. It excludes padding outside the descriptor's valid
sample range. Multi-segment and RIS waveforms require a different time axis and are not
plotted by this plugin.

## Hardware-free tests

Build the qmake projects in [tests/](tests) with the same Qt toolchain as the plugin:

- `VicpTransportTests`: fragmented TCP replies, large binary transfers and error handling.
- `WaveformDecoderTests`: sample bounds, padding, scaling, byte order and malformed data.
- `PluginLifecycleTests`: load the actual plugin DLL by setting `LECROY_TEST_PLUGIN` to
  its absolute path. The scope simulation binds TCP port 1861 on loopback; that test
  is skipped if the port is occupied.
