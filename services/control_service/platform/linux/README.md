# Linux control backend

The service reads/writes the default output sink's master volume with `pactl` (PulseAudio or PipeWire's PulseAudio compatibility server). It queries the active MPRIS player and metadata, including playback status and artwork URL, and issues previous/next/play-pause commands through `playerctl`. Playing and paused sessions are considered active, so pausing keeps the floating window visible; stopped or unavailable players hide it.

Qt Multimedia controls streams created by this application, not system-wide MPRIS sessions or the default device volume. The existing external tools are used as the system integrations. Runtime requirements are `pactl`, a PulseAudio-compatible server, and `playerctl`; missing tools/session/sink are reported rather than silently treated as a successful operation.

Linux code and backend selection are present but were not built or tested in this Windows-only phase.
