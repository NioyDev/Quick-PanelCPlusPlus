# Linux Bluetooth backend

The service reuses the existing BlueZ `bluetoothctl` integration for radio power, paired/known device listing, generic Classic/BLE connection and disconnection, and adapter restart. It starts `bluetoothctl` with an argument list (not through a shell) and performs calls on the service worker thread.

Qt Bluetooth is the preferred API when it covers the required behavior. Qt 6.8 documents Classic Bluetooth support on Windows but not Linux, and its cross-platform device discovery/LE APIs do not expose this module's complete existing contract (remembered-device listing, generic device connection, and adapter restart). The existing Linux contract therefore needs the BlueZ system tool for now. A future implementation can replace this backend with BlueZ D-Bus while preserving the IPC contract.

The `bluetoothctl` executable, a working BlueZ daemon/controller, and user permissions are runtime requirements. Missing hardware or unavailable BlueZ is reported in the snapshot; no privileged command or permission change is attempted.
