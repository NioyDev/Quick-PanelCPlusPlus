# Windows date/time settings backend

The service opens the classic Date & Time Control Panel with `control.exe timedate.cpl` first. The Settings URI (`explorer.exe ms-settings:dateandtime`) is a fallback: in a headless `QCoreApplication`, starting Explorer can succeed without the URI handler presenting a settings page, so it is not treated as the reliable primary path. Launching uses Qt `QProcess`; no Win32 or C++/WinRT API, package identity, or elevation is required. The service reports a launch failure to the UI instead of closing the calendar popup as though the settings page opened.
