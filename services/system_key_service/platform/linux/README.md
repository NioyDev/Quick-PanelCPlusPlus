# Linux System Key backend

Qt `QKeySequence` only represents application-local shortcuts; it does not grab system-wide keys or manage desktop keyboard-repeat/layout settings. This backend uses Xlib global grabs and a `QSocketNotifier` for the persistent X connection, plus the existing Xfce/ XKB utilities (`xfconf-query`, `xset`, and `setxkbmap`) for settings and custom shortcuts.

The global panel toggle remains `Super+K`. The backend needs an X11 display and Xfce keyboard-shortcut configuration; under Wayland or without those tools, affected operations report an explicit unavailable/operation error. CMake selects this backend only on `UNIX AND NOT APPLE` and links `X11::X11`. Linux is not configured or tested in the current Windows-only development phase.
