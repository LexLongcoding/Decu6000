**Decu6000** - an anime-inspired, mid-90s cyber-industrial / glitch / trip-hop drum synthesizer.
16 fully synthesized voices, a gated reverb, and the Bio-Neural Engine. Free and open source (AGPL-3.0-or-later).

## New in 0.10.1
- **SEQ ON / OFF** replaces the PLAY button. The sequencer is **off by default**, so pressing play in
  the DAW no longer plays the selected pattern on bars where you haven't asked for it. Patterns play when
  SEQ is on, or while their trigger key is held. SEQ ON can be automated in the DAW ("Seq On").
- With the DAW stopped, switching SEQ on runs Decu6000's own clock as PLAY did; starting or stopping the
  DAW stops the own clock but leaves SEQ on.
- Projects saved with 0.10.0 open with SEQ off: switch it on (or use trigger keys) to hear their patterns.

## New in 0.10.0
- **Step sequencer (SEQ VIEW)**, ported from Dzira's sequencer and drawn in Decu6000's colours:
  16 pattern slots x 16 lines (one per pad) x 64 steps, with **velocity**, **accent**, **probability**,
  **roll** (x2-x8), **shift**, **swing** (per pattern, switchable per line), per-line **length**,
  **mute / solo**, **live roll**, and **song mode** (64 entries with LOOP / END).
- Follows the DAW's tempo, transport, loop and song position; **PLAY** runs it without the DAW.
- **Trigger keys** (notes 84-99 by default) play a pattern while held; **SOURCE** chooses whether the
  sequencer, MIDI notes, or both play the pads; **REC** records your playing into the pattern.
- **Pattern save / load:** SAVE / LOAD next to the slots - whole sets (16 patterns + song) by name, or
  single patterns into any slot; `.decupat` files shared by the plug-in and the Standalone; a `*` shows
  unsaved changes. Copy / paste patterns and lines too. Everything is also saved with your project.
- **Standalone autosave:** the Standalone now saves its state every couple of seconds, so a crash or a
  forced quit no longer loses your work (before, it only saved when the window was closed normally).
- The manual has a new chapter on the sequencer.

## New in 0.9.1
- **Fixed:** the patch jumped back to INIT when playback stopped or a loop restarted (seen in Cubase).
  Patches are now chosen only in Decu6000's own patch browser; they no longer appear in the DAW's
  preset/program menu. DAW presets still work. If Decu6000 is already in a project, you may need to
  remove it from the track and insert it again so the DAW notices the change.

## Downloads
| File | What |
|---|---|
| `Decu6000-*-Windows-x64.zip` | Windows 64-bit: **VST3** plug-in + **Standalone** app |
| `Decu6000-*-Linux-x86_64.tar.gz` | Linux x86_64: **VST3** plug-in + **Standalone** app |
| `Decu6000-*-User-Manual.pdf` | The full user manual |

## Install
- **Windows VST3:** copy the `Decu6000.vst3` folder to `C:\Program Files\Common Files\VST3\` and rescan in your DAW.
- **Windows Standalone:** run `Decu6000.exe`. If Windows shows "Windows protected your PC", click **More info -> Run anyway** (the app isn't code-signed).
- **Linux VST3:** copy `Decu6000.vst3` to `~/.vst3/`. **Standalone:** run `./Decu6000` (ALSA or JACK).
- In the Standalone, click **Options -> Audio/MIDI Settings** to pick your audio output and MIDI controller.

Each download includes an INSTALL file, the license and the manual.

## What's inside
- **11 machine voices:** kick, snare, closed/open hats, crash, ride, three toms, two FM percussion voices
- **5 bio-neural voices:** Crystal Impact, Liquid Metal, Synthetic Breath, Digital Perc, Bio Burst
- **Bio-Neural Engine:** global instability that "awakens" as you play - stutters, crush, bits, tape wow, micro-timing, probability; LUCID (how unstable) + BLEND (how much, full left = off)
- **Gated reverb** on the master
- **Rack view**, **pad view** and **seq view**; built for 4x4 pad controllers like the Akai MPD18, works with keyboards too
- **Step sequencer:** 16 patterns x 16 lines x 64 steps, velocity / accent / probability / roll / shift / swing, song mode, DAW sync
- **MIDI learn** for pads and knobs; pad layouts for pads, keyboards and General MIDI
- **Patches:** save/recall, 7 factory patches, shared between plug-in and standalone
