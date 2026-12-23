# Now Playing and browsing behavior

Owner-approved extension to the original design, including the later independent
queue decisions and the request to reveal the current song on playlist entry.

## Browsing

Albums has one album chooser: the larger browser list. Genre, Artist, search,
year and folder restrictions narrow the available albums and their songs. The
small Album facet is hidden there. Artists likewise uses one artist chooser.
Choosing a browser group preserves upstream filters and keeps sibling groups
available. Active filters are visible and can be cleared explicitly. A partial
album shows matching/total track counts and offers Show full album.

Each view, playlist, collection and folder remembers filters, group, search scope,
sorting, selected occurrences and scroll. Re-entering an ordinary view restores
that state. Re-clicking the same destination does not reset it. Last local session
also restores browsing state across launches.

Entering the active normal playlist selects and scrolls to its exact playing
occurrence, including repeats. Filters that exclude that occurrence are cleared
with an explanatory notice on this explicit navigation. Sorting is preserved.
During ordinary playback advancement, markers update without changing selection
or scrolling. Now Playing entry reveals its current head similarly.

## Two independent playback sources

Now Playing is a persistent ordered queue. Its head stays visible during playback
and is consumed after completion; an empty queue stops without refill. It has no
shuffle or repeat. Each addition is an independent occurrence, including duplicate
songs. Normal playlists play directly, retain entries, and retain shuffle/repeat.
Switching sources pauses the previous source and remembers its position. Neither
source automatically takes over when the other finishes. Play/Pause controls the
active source regardless of browsing view.

Double-click/Play on a library song inserts a new queue occurrence at the front
and starts it immediately. The interrupted queue entry stays next with its saved
position. Starting a normal playlist does not populate Now Playing. Explicit Add
actions may copy displayed or selected songs from a normal playlist into the queue.

Add All appends the entire filtered table in displayed order, including offscreen
rows. Add Selected appends selected rows in displayed order. Adding to an empty
queue starts it only if playback is idle. Adding while a normal playlist is playing
builds the queue quietly; additions to a nonempty queue preserve paused/playing
state. Merely browsing/filtering does not add anything.

Waiting queue entries can be reordered singly or as a selected group by drag and
keyboard. The active head stays at the top. Remove Selected, Clear Queue and Undo
operate only on occurrences, never audio files. Removing the head advances while
preserving paused/playing state; clearing the active queue stops it. Natural
consumption is not a manual Undo action and must not resurrect finished entries.
Queue errors are visible; unavailable entries cannot trap playback in a retry loop.

## Interface

Now Playing is first in the sidebar above Music, with a count including its head
and an indicator only when it is actively playing. Opening it does not start or
switch playback. A saved nonempty queue takes priority on app launch, restored
paused at its saved position; otherwise existing startup choices apply.

Move Scan Selected Folders and Open for Playback to File (preserving menu actions
and shortcuts). Replace their toolbar buttons with Add All to Now Playing (count)
and Add Selected to Now Playing (count). Disable each when its source is empty;
the selected button remains visible with a selection-help tooltip. Buttons wrap
on narrow windows. Now Playing instead shows queue-editing controls. Context menus
expose Add Song/Add Selected/Add All. Batch additions keep the browsing view and
show a brief result with Undo.

The player identifies its active source. Track rows have separate selection,
current-playback and queue-membership indicators. Return to source restores the
browsing context captured for the current entry/batch, including its filters and
sort. One-time files remain excluded from persisted queues/sessions and browsing
provenance. Existing history-pause, recovery, read-only and file-safety rules remain.

## Implementation and verification plan

1. Extend queue occurrence/state handling for consumption, resume positions,
   grouped edits, source contexts and safe persistence; retain normal playlist
   playback and migrate older saved sessions without dropping their entries.
2. Integrate independent playback sources, source-aware actions, consuming EOF,
   interrupted resumption, startup restoration and exact-occurrence navigation.
3. Implement unified filtering, per-view browsing memory, playback markers and
   the toolbar/sidebar/queue editing interface. Retain prior alphabetical sorting.
4. Exercise generated PCM through the real audio engine across queue completion,
   interruption, duplicates, edits, source switches, privacy, failures and restart.
   Exercise filter consistency, partial albums, state restoration, active-playlist
   reveal and both normal/narrow/large-text desktop layouts.
5. Run required regressions on macOS and emulated Linux, rebuild personal DMG and
   Linux bundles, verify installed/relocated apps offline, inspect signatures,
   source manifests, checksums and notices, and record evidence and actual limits.

No publication, commit or push is included. Existing Spotify prerequisites,
physical optical-drive/Linux-output limits and public distribution limits remain.
