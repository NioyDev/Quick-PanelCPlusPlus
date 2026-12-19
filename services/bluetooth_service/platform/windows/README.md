# Windows Bluetooth backend

The Windows service reuses the existing Windows radio and device implementation. It uses WinRT for radio state and Bluetooth Classic/BLE connection state, and Win32 Bluetooth APIs for remembered devices and service activation. Restarting the Bluetooth service may request elevation through the existing Windows shell operation.

Qt Bluetooth 6.8 covers discovery, Classic sockets, and BLE on Windows, but the existing UI contract also needs enumeration of remembered devices, generic connect/disconnect by address across Classic and BLE, and restarting the Windows Bluetooth service. Qt does not provide that complete contract, so the existing WinRT/Win32 backend is retained behind the service backend interface.

This path preserves the existing unpackaged development behavior; no MSIX or package identity is introduced by this migration. Hardware operations run in the service process, not in the UI.
