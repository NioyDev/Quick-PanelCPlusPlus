# Linux date/time settings backend

The service uses Qt `QProcess` to launch a date/time panel for the active desktop environment, preferring the desktop indicated by `XDG_CURRENT_DESKTOP` and then trying known fallbacks: GNOME `gnome-control-center datetime`, KDE Plasma `kcmshell6 kcm_clock` / `kcmshell5 clock`, Cinnamon, MATE, Budgie, LXQt, and Xfce. It only reports success when a launcher executable exists and starts; otherwise it returns a clear error to the UI. No QtDBus or direct desktop-specific API is required.

This backend is included for Linux but was not configured, built, or tested in the current Windows-only phase.
