# Linux battery backend

The battery service uses QtDBus against the system bus:

- UPower (`org.freedesktop.UPower`) provides the aggregate display battery
  device and normalized battery state, percentage, health, power rate,
  temperature, and remaining time.
- power-profiles-daemon (`net.hadess.PowerProfiles`) provides the supported
  profiles and the active profile; profile changes write its `ActiveProfile`
  property.

When QtDBus is not installed at configure time, this backend compiles with
battery and profile capabilities reported unavailable. When UPower is missing
or no system battery exists, the service reports the reason without restarting.

This backend has not been built or runtime-tested on Linux in the current
Windows-only validation environment.
