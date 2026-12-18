# Linux battery backend stub

The Linux backend is intentionally unavailable in this Windows-only migration step.

Planned implementation: use UPower over QtDBus for battery state and properties,
and the appropriate D-Bus power-profiles service for profile operations. This
backend must preserve the normalized `BatterySnapshot` and error semantics used
by the Windows service. No Linux build or runtime validation is part of this step.
