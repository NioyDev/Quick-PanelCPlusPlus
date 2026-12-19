# Windows control backend

The service polls Global System Media Transport Controls (GSMTC) for the current session's playback status and metadata, and uses WASAPI `IAudioEndpointVolume` to read/write the default output device's master volume. Media transport commands target the current GSMTC session. Playing and paused sessions are considered active, so pausing does not hide the floating window; a stopped/closed or missing session hides it.

Qt Multimedia controls streams created by this application; it does not expose a system-wide media session or master endpoint volume. GSMTC and WASAPI are therefore used in this isolated Windows backend. These APIs work without MSIX/package identity for this existing unpackaged application path. No hardware/media APIs run in the UI process.
