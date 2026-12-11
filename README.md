# Pad-O-Matic

(Formerly Granular-DI-Synth; the folder and build targets keep the old name.)

Play a guitar or bass into it and get a lush, sustained granular cloud that
carries on after the note.

- **Sample / Mix / Live** picks what the cloud is made of: a loaded sample
  (transposed to your note), your own playing, or both (set with **Blend**).
- **Sustain**, **Space**, **Shimmer**, **Sub** and **Tone** shape the pad.
- **Freeze** holds the cloud so you can play over it.
- Hover over any control for what it does.

See [docs/SPEC.md](docs/SPEC.md) for the design notes.

## Samples

Drop a `.wav`, `.aif` or `.flac` onto the plugin window, or use **Load
Sample...**. The session saves the file's path (not the audio), so keep the
file where it is.

## Building

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target GranularDiSynthPlugin_Standalone -j 4
```

First configure fetches JUCE 9.0.0 via `FetchContent` — that step needs
network access and takes a few minutes.

## Testing

```bash
cmake --build build --target GranularDiSynthTests -j 4
./build/GranularDiSynthTests
```

## Releasing

See [docs/RELEASE_PROTOCOL.md](docs/RELEASE_PROTOCOL.md) (same pattern as
MidiDestruct/SampleForge: tag `main` with `vX.Y.Z`, CI verifies the tag is
reachable from `main` before publishing).
