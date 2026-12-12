# Pad-O-Matic

(Formerly Granular-DI-Synth.)

Play a guitar or bass into it and get a lush, sustained granular cloud that
carries on after the note.

- **Sample / Mix / Live** picks what the cloud is made of: a loaded sample
  (transposed to your note), your own playing, or both (set with **Blend**).
- **Sustain**, **Space**, **Shimmer**, **Sub** and **Tone** shape the pad.
- **Freeze** holds the cloud so you can play over it.
- **Expression** is a wheel you can drag, or move with a MIDI mod wheel (CC1)
  or expression pedal (CC11) if your host sends MIDI to the plugin, or automate
  from the host. Click a knob to light the lamp in its centre and the wheel
  moves that knob, from where you set it up to its maximum.
- Hover over any control for what it does.

See [docs/SPEC.md](docs/SPEC.md) for the design notes.

## Samples

Drop a `.wav`, `.aif` or `.flac` onto the plugin window, or use **Load
Sample...**. The session saves the file's path (not the audio), so keep the
file where it is.

## Installing on another Mac

Needs the Xcode command line tools and CMake. This builds the VST3, copies it to
`~/Library/Audio/Plug-Ins/VST3` and signs it (quit your DAW first):

```bash
./scripts/install-vst3.sh
```

## Building

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target PadOMaticPlugin_Standalone -j 4
```

First configure fetches JUCE 9.0.0 via `FetchContent` — that step needs
network access and takes a few minutes.

## Testing

```bash
cmake --build build --target PadOMaticTests -j 4
./build/PadOMaticTests
```

## Releasing

See [docs/RELEASE_PROTOCOL.md](docs/RELEASE_PROTOCOL.md) (same pattern as
MidiDestruct/SampleForge: tag `main` with `vX.Y.Z`, CI verifies the tag is
reachable from `main` before publishing).

## License

[GPL-3.0](LICENSE).
