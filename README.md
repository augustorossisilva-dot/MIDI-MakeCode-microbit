# MIDI Poly (micro:bit V2)

4-voice polyphonic MIDI player extension for micro:bit V2 using the CODAL audio mixer.

## Usage
1. Call `midiDecoder.playString(raw)` with a raw binary MIDI string.
2. Call `midiDecoder.update()` inside a `basic.forever` loop.
