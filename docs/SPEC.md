# Granular-DI-Synth — Spec

A JUCE audio-effect plugin that takes a direct instrument signal (guitar or
bass DI — no amp, no distortion, just the raw pickup output) and uses it to
drive a granular synthesis engine. You play a note; the plugin detects the
pick/pluck attack and the pitch, then fires a cloud of grains — pulled from
a loaded sample — pitched and timed to match what you just played. The
sonic identity comes from the sample, not the string.

Couch-coding project. No deadline, no monetization target — build it in
sittings, keep each sitting's output actually working.

## Why this instead of pitch-to-MIDI + sampler

MIDI quantizes into discrete note-on/note-off events and loses everything
between them. Granular synthesis stays continuous: a bend can continuously
slide the grain read-position or pitch ratio, vibrato can modulate grain
pitch smoothly, pick-attack intensity can drive grain density in real time.
The playing stays expressive instead of getting boxed into note events.

## Direction (2026-12-11)

The goal is atmospheric: play a guitar into it and get a lush wash. The input
swells a continuous cloud of long, overlapping grains that carries on after
the note, with shimmer, freeze and built-in reverb. The playing sets the
cloud's size and key; the loaded sample is its sound.

A Sample / Mix / Live switch picks the grain source (Blend sets the balance in Mix): the loaded sample or a
recording of the guitar. The recording is level-evened and only advances
while there is playing, so the cloud sustains from the last thing played.

The signal flow and onset-triggered design below is the original v0 and no
longer matches `Source/Cloud/CloudEngine.h`.

## Signal flow

```
DI in (mono)
  │
  ├─────────────────────────────────────────────┐ (dry path)
  │                                              │
  ▼                                              │
Onset Detector ──trigger──▶ Grain Engine         │
  │                             ▲                │
  ▼                             │                │
Pitch Tracker ──freq (Hz)───────┘                │
                                 │                │
                          (reads Source Sample)   │
                                 │                │
                                 ▼                ▼
                            grain output ──▶ dry/wet mix ──▶ out
```

- **Onset Detector** watches the input envelope for pick/pluck transients
  and fires a trigger event per attack.
- **Pitch Tracker** estimates the fundamental at the moment of (and
  shortly after) each trigger.
- **Grain Engine** owns a pool of grain voices. Each trigger spawns a
  burst of grains read from the loaded source sample, pitch-shifted by
  `detectedFreq / sourceRootFreq`, windowed (Hann), with randomized
  position/pan/pitch jitter controlled by the "chaos" parameters.
- Output is mixed against the untouched dry signal via a dry/wet control —
  useful both for "texture layered under my tone" and "100% wet, guitar as
  pure controller" use cases.

## Guitar vs. bass — why it's a mode, not just "lower the pitch range"

- **Fundamental range.** Guitar low E ≈ 82 Hz; bass (4-string) low E ≈
  41 Hz, 5-string low B ≈ 31 Hz. Pitch-tracking window size scales with the
  lowest frequency you need to resolve (YIN needs roughly 2 full periods),
  so bass needs a noticeably longer analysis window — which also means
  more latency between pluck and detected pitch. That's an inherent
  tradeoff, not a bug: exposed in the UI as "tracking latency" so it's not
  a surprise.
- **Attack shape.** Bass attacks (especially fingerstyle) are typically
  softer and slower-rising than a pick attack on guitar, so the onset
  detector's sensitivity/threshold and debounce window need different
  defaults or bass notes get missed or double-triggered.
- **Practical effect:** `InstrumentProfile` bundles onset threshold, min/max
  tracked frequency, and analysis window size as one switch (Guitar / Bass)
  instead of five separate knobs to retune by hand.

## Architecture

Mirrors MidiDestruct: a pure-logic `Core` static library with no JUCE
audio-processor/GUI dependencies, so the DSP is unit-testable in isolation;
a thin `Plugin` target wraps it as a real VST3/AU/Standalone.

```
GranularDiSynthCore (static lib)
  Onset/OnsetDetector       — envelope-based transient detection
  Pitch/PitchTracker        — YIN pitch estimation
  Grain/GrainVoice          — single grain: position, length, pitch ratio, pan, envelope
  Grain/GrainEngine         — voice pool, scheduling, rendering
  Profile/InstrumentProfile — Guitar / Bass parameter presets

GranularDiSynthPlugin (JUCE plugin: VST3, AU, Standalone)
  PluginProcessor — owns Core objects + APVTS, does the mixing or generative rendering
  PluginEditor    — minimal controls; no custom UI investment yet (see below)
```

## Parameters (APVTS)

| ID | Range | Default | Notes |
|---|---|---|---|
| `instrumentMode` | Guitar / Bass | Guitar | selects `InstrumentProfile` |
| `density` | 1–40 grains/sec | 12 | grains spawned per trigger burst |
| `grainSizeMs` | 10–150 ms | 60 | per-grain length |
| `positionJitter` | 0–1 | 0.15 | randomizes grain start position around root |
| `pitchJitterCents` | 0–100 | 5 | randomizes per-grain pitch |
| `dryWet` | 0–1 | 0.6 | dry/wet mix |
| `outputGain` | -24–12 dB | 0 | output trim |

## Non-goals (for now)

- No custom UI/LookAndFeel work yet. [[waveforge_ui_feedback]] — the UI
  built for WaveForge didn't match the vision and got pulled while the CLI
  core survived; the lesson carried here is to keep the DSP core solid and
  testable before investing in a bespoke interface. `PluginEditor` starts
  minimal (sliders + a load-sample button) — ask before building a real UI.
- No hex-pickup / per-string processing.
- No built-in sample library — user loads their own `.wav`. A tiny
  synthesized default (a decaying sine "pluck") ships so the plugin is
  audible immediately with nothing loaded.
- No time-stretch-independent-of-pitch mode — playback ratio is a single
  pitch/speed control, same as classic granular engines.

## Roadmap

1. **Scaffold** (this sitting) — project builds, loads, passes through
   dry signal, onset/pitch/grain Core classes exist with real (not stub)
   logic and unit tests.
2. **Make it musical** — tune onset/pitch defaults by ear against a real
   DI guitar and DI bass signal; expose tracking latency in the UI.
3. **Sample management** — drag-and-drop loading, remember last-loaded
   sample in plugin state (`getStateInformation`).
4. **Real editor** — only after the DSP feels good to play, and only if
   still wanted at that point.
