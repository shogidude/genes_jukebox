# Ripping audio CDs

Open **File → Rip Audio CD…**. The window is independent of playback, so you can
browse and play music while copying a disc. Drives are queried only when this
window is opened or refreshed. Without hardware it shows **No optical drive
connected**; the rest of the player works normally.

1. Connect a CD-capable drive, insert an audio CD, and click **Refresh Drives**.
   Select the drive and click **Read CD**.
2. Check the tracks to copy. Edit their titles and artists, and optionally fill
   in album, album artist, genre and year. Metadata is entered locally; there is
   no online disc lookup or metadata account. Data tracks cannot be selected.
3. Choose **MP3** or **Ogg Vorbis**, and a quality preset. **High** is the default.
4. **Choose Folder…** selects where the new files go. The preview shows names
   such as `01 - First Light.mp3`. Use a separate album folder to avoid collisions.
5. **Rip Selected** starts copying. **Cancel** keeps completed tracks and removes
   unfinished output. Closing this window or quitting the app cancels and cleans
   up the job. Existing files are never overwritten.
6. **Open Output Folder** shows the results. Use **Scan Selected Folders…** to
   review and add them to the library when wanted; ripping never imports them
   automatically. **Eject** is available while idle.

Unsafe filename punctuation becomes underscores; the original Unicode text is
retained in the audio tags. Track numbers/totals and the entered title, artist,
album artist, album, genre and year are stored. Blank metadata remains blank.
Very high / High / Standard / Compact use LAME VBR qualities 0 / 2 / 4 / 6 and
Vorbis qualities 0.8 / 0.6 / 0.4 / 0.2. Original 44.1 kHz stereo CD samples reach
the encoder without playback gain, EQ, fades or normalization. MP3 timing and
encoder-delay information is finalized before saving the finished file.

This basic ripper supports ordinary 16-bit stereo audio tracks on single-session
CDs. Data tracks, DVD/Blu-ray audio, multi-session discs, pre-emphasis and
four-channel tracks are not converted. A reported read failure gets at most three
attempts, then the job stops and retains completed files. Secure-rip comparison,
drive-offset calibration, hidden pregap extraction, CD-Text and AccurateRip are
not implemented. Successful drive reads do not establish perfect damaged-disc
extraction.

## Worker and file safety

The bundled `gene-cd-worker` receives a bounded JSON request through a pipe. It
accepts only OS-enumerated optical drives, opens them read-only, uses native CD
audio APIs, and rechecks the TOC before and after each track. No shell command,
network request or library-profile access is involved. Drive operations and
encoding run in that separate process. The UI has a 45-second inactivity watchdog
and can terminate the worker when canceled.

The parent creates private temporary files in the chosen directory and retains
directory/file identities. The worker writes only those files, flushes each
finished stream and publishes it with an exclusive rename (or a no-replacement
link on older Linux systems). The parent verifies completed-file identities and
removes only its remaining partial files after worker exit. Source recordings,
unrelated files and the CD are unchanged. Power loss or forcibly terminating the
whole app may leave a hidden `.gene-rip-….part` file; that unfinished file may be
removed manually.

## Verification and hardware limits

`gene-cd-tests` generates fictional CD sectors and exercises production encoding,
then decodes MP3/Vorbis through the player to check stereo samples, duration,
seek and Unicode metadata. It also tests TOC bounds, filenames, collisions,
substituted paths, retries, changed discs and short reads. UI/process checks cover
the absent-drive state, File menu, folder picker, concurrent playback, cancel and
retry, simulated eject, worker crash/hang, timeout, quit and partial cleanup.
The owner's recordings and library are not used.

**Physical drive reading, eject and unplug remain unverified: no optical drive is
available.** After connecting one, use an isolated profile and a known audio CD
to check detection, actual track boundaries, MP3/Ogg playback and seek, cancel,
eject, removal, USB unplug, damaged-disc errors and unchanged existing files.
Check both an audio-only CD and a single-session mixed audio/data disc. These
hardware checks must not be represented as simulated successes.

`./scripts/build-package.sh` rebuilds the feature in the Mac DMG and Linux archive.
The relocated packaged checks run the encoders and native desktop workflows with
internet APIs denied. Evidence is kept in Git-ignored `docs/evidence/cd-ripping/`.

References: Apple's SDK `IOCDMediaBSDClient.h`, `IOCDTypes.h` and
[I/O Kit storage-family documentation](https://developer.apple.com/library/archive/documentation/DeviceDrivers/Conceptual/IOKitFundamentals/Families/Families.html);
Apple's [CD audio byte-order reference](https://github.com/apple-oss-distributions/cddafs/blob/main/AIFFSupport.c);
Linux `linux/cdrom.h`; [LAME releases](https://lame.sourceforge.io/download.php)
and [Xiph releases](https://xiph.org/downloads/). Exact source archives, licenses
and setup options accompany the personal packages.
