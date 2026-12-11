# Granular-DI-Synth

A guitar/bass DI signal drives a granular synthesis engine: play a note,
the plugin detects the pick/pluck attack and pitch, then fires a cloud of
grains — pulled from a loaded sample — pitched and timed to match what you
just played.

See [docs/SPEC.md](docs/SPEC.md) for the full design (signal flow, why
guitar and bass need different tracking profiles, parameters, roadmap).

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
