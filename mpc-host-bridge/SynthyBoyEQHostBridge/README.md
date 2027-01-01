# SynthyBoyEQHostBridge (MPC OS 3.11+)

Optional pure-Lua host bridge following the `SynthyBoyHostBridge` pattern for MPC OS 3.11+ (Scripting Interface 1.0). SynthyBoyEQ runs cleanly without it.

## Installation

Copy this folder (without modifying the root filesystem) to:

```text
<User internal storage>/MPC Documents/Devices/SynthyBoyEQHostBridge/
```

Enable **Preferences > Enhancements > Enable Enhancements** and **Unverified Controller Scripts**. Matching built-in MPC MIDI ports on `input=` (with no `output=` or `checksum=` line) loads the script automatically without external hardware.

## IPC on MPC OS 3.11.0.12

Hardware checks on MPC OS 3.11.0.12 established that `mpc.filesystem` exposes only `{Help:function}` (`Read`/`Write`/`Delete` are `nil`), `io`/`os` are disabled, and `/usr/bin/MPC` exports no `lua_*` symbols, while `_G.loadfile` and `package.loadlib` work inside the same `/usr/bin/MPC` process.

- C++ (`platform/MPC/SDKAdapter/include/SDKAdapter/HostBridge.h`) atomically writes `/tmp/synthyboyeq-host-cmd.lua` containing the `dladdr`-discovered plugin `.so` path, `seq`, `cmd`, and command parameters.
- The Lua script loads `/tmp/synthyboyeq-host-cmd.lua` via `_G.loadfile` every 50 ms and binds seven no-arg `extern "C"` callbacks exported by `synthyboyeq_mpc.so` (`sbeq_bridge_heartbeat`, `sbeq_bridge_os_311`, `sbeq_bridge_mode_track_edit`, `sbeq_bridge_mode_other`, `sbeq_bridge_popup_none`, `sbeq_bridge_popup_qlinks`, `sbeq_bridge_popup_other`) via `package.loadlib` to update in-process atomics.

## Behavior

- Hides the GPU overlay and suppresses overlay touch/wheel input when `CurrentMode ~= "Track Edit"` or a covering host popup is open (`"Q-Links"` is ignored; `"Insert Effect Parameter Edit"` is treated as an active uncovered insert-effect editor regardless of underlying mode).
- Closes open host list popups via `mpc.ui.popups.CloseCurrentPopup()` (or `mpc.tui` tap when coordinates are supplied), before falling back to MpcKit's evdev tap injection.
- Surfaces display attach errors, refused invalid host edits, and rejected structural requests via `mpc.ui.ShowTUIFeedback` (deduplicated per 1500 ms).
