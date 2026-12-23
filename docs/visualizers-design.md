# Three new local visualizers

Owner-approved extension: Liquid Light Show, Midnight Neon Drive and Orbital Bloom.
Keep Aurora, Kaleidoscope and Fireflies, including their existing preset identifiers.

## Visual design

- **Liquid Light Show:** layered, deforming oil-like pools with translucent color,
  bright interference contours, inner eddies and fine floating droplets. Bass
  swells broaden the pools; sustained energy bends their shapes; high-frequency
  energy adds glints. Palettes: Prismatic Oil, Deep Ocean, Golden Hour.
- **Midnight Neon Drive:** forward travel along a curved luminous road, perspective
  road markings and terrain, layered mountain silhouettes, a banded sun/moon,
  star field and occasional shooting stars. Low frequencies lift terrain and road
  light; accents send pulses toward the viewer. Palettes: Miami Sunset, Electric
  Tokyo, Moonlit Desert. Reduced motion keeps the horizon and camera steady and
  greatly slows travel.
- **Orbital Bloom:** a depth-sorted particle flower with translucent petal ribbons,
  fine orbital filaments, a luminous breathing core and accent halos. Thousands
  of small particles form a coherent sculpture rather than filling the whole
  screen randomly. Palettes: Celestial Opal, Ultraviolet, Solar Gold.

## Controls and behavior

Use the same scenes and controls in Music Responsive and Ambient modes. Reactive
input remains the bounded local audio worker's bass, high-frequency and transient
estimates plus broad energy; smooth their attack/release in the visual window.
Ambient uses only its own monotonic clock and seed, never audio state, metadata,
artwork or provider data. Existing Spotify guards remain in force.

Offer Calm, Balanced and Dramatic intensity presets plus custom intensity and speed.
Automatic color journeys slowly rotate each palette using animation time, without
restarting on track changes; the checkbox can lock a palette. Reduced motion slows
travel/rotation and suppresses strong accent movement. Persist all controls in
favorite presets, migrate old favorites with unchanged scene/palette identifiers,
and remember the latest configuration separately for the two modes.

Put controls in an opaque readable footer with wrapping action rows. Make the
artwork fill the remaining canvas with no controls painted across it. Fullscreen
starts with the footer hidden; a visible Controls button or H restores it. F or
double-click toggles fullscreen; Escape returns to the window before closing it.
Monitor selection uses current screen objects and survives screen-list changes.
Reactive windows retain existing local-playback stop behavior. Ambient continues
in silence. Closing the scene stops its timer and does not change playback.

## Rendering and verification

Use original procedural QPainter geometry and gradients, composed through the
existing Qt/Metal path on supported Macs, with the existing raster fallback.
Bound resolution and particle/path counts; adapt render size if frames are slow.
No new runtime library, texture download, shader compiler, system capture or API
request. Keep generated render tests deterministic for a fixed configuration/time.

Verify actual production rendering for distinct composition, time evolution,
audio-band response, Ambient independence, palette journeys, intensity and reduced
motion. Save representative frames and inspect all three visually. Measure real
frame costs at normal/fullscreen sizes. Exercise local decoder playback concurrently
with controls, presets/reopen, fullscreen, narrow/large-text layout and shutdown.
Run regression suites and native UI checks on macOS and available Linux/Xvfb,
then rebuild and verify relocated packages and the Mac DMG under original design
§10. Record failures/fixes, measurements, screenshots, integrity and actual limits.

Preserve existing uncommitted work. No commit, push or publication is included.
