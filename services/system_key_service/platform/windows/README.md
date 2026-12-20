# Windows System Key backend

Qt provides `QKeySequence` for shortcuts handled by this application, but does not provide system-wide hotkey registration or keyboard-repeat settings. This backend therefore uses Win32 `RegisterHotKey`, `UnregisterHotKey`, and `SystemParametersInfo` only within this directory.

The global panel toggle remains `Ctrl+K`; custom shortcut commands are launched through Qt `QProcess`. No package identity or elevation is required. Windows does not expose a supported toggle for enabling/disabling key repeat through this implementation, and layout selection remains unsupported as in the previous backend.
