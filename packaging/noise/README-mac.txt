noise plugin for macOS (VST3 + AU)
==================================

The noise plugin browses the same library as the noise desktop app,
inside your DAW. Install the desktop app first and add your sample
folders there; the plugin picks the library up automatically. Same
serial and 7-day trial as the desktop app.

Install
-------
1. Copy noise.vst3 to:
     ~/Library/Audio/Plug-Ins/VST3/
   (In Finder: Go > Go to Folder, paste the path above.)
2. Copy noise.component to:
     ~/Library/Audio/Plug-Ins/Components/
3. Clear the download quarantine flag, or some DAWs will silently
   skip the plugin (the build is not code-signed yet). In Terminal:
     xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/noise.vst3
     xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/noise.component
4. Rescan plugins in your DAW. The plugin appears as "noise" (DJDD)
   in the effects list. Logic users: it is an Audio Unit effect.
5. Put it on a track, search, audition, then drag samples straight
   onto a track in your DAW.

Notes
-----
- Rate sync: playback speed follows the host BPM and pitch follows
  with it, like vinyl. It is not time-stretch.
- M4A/AAC samples show "preview unavailable" in the plugin; dragging
  them into your DAW still works.
- The plugin never changes your library; tags, ratings and favourites
  are edited in the desktop app.
