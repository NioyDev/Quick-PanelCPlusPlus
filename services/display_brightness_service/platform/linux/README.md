# Linux display brightness backend

The service uses the kernel backlight interface exposed through
`/sys/class/backlight`; it does not depend on `brightnessctl` or another external
program. It reads `brightness` and `max_brightness`, normalizes the current value
to the shared 0-100 percentage, and writes the corresponding value to each
available backlight device.

Writing usually requires a system permission policy (for example, udev/logind
or a root-owned helper configured by the distribution). The service reports
`Unavailable` when no backlight device exists and `OperationFailed` when the
files cannot be updated. It does not change permissions or elevate privileges.

No Linux build or runtime validation was performed in this Windows-only work
session.
