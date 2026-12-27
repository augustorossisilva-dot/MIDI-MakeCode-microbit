//% color="#9b59b6" icon="\uf001" block="MIDI Decoder"
namespace midiDecoder {
    /**
     * Loads a MIDI string from the SD card and plays it with real 4-voice polyphony.
     */
    //% block="play MIDI string %raw"
    //% shim=midiPlayer::playString
    export function playString(raw: string): void {
        // Simulator fallback (real polyphony runs on V2 hardware)
    }

    /**
     * Loads and plays a MIDI string only once until resetOnce() is called.
     */
    //% block="play MIDI string %raw once"
    //% shim=midiPlayer::playStringOnce
    export function playStringOnce(raw: string): void {
    }

    /**
     * Resets the one-shot lock so another MIDI can play.
     */
    //% block="reset MIDI once flag"
    //% shim=midiPlayer::resetOnce
    export function resetOnce(): void {
    }

    /**
     * Pauses playback.
     */
    //% block="pause MIDI"
    //% shim=midiPlayer::pause
    export function pause(): void {
    }

    /**
     * Resumes playback.
     */
    //% block="resume MIDI"
    //% shim=midiPlayer::resume
    export function resume(): void {
    }

    /**
     * Toggles between pause and resume.
     */
    //% block="toggle pause MIDI"
    //% shim=midiPlayer::togglePause
    export function togglePause(): void {
    }

    /**
     * Stops playback and resets position.
     */
    //% block="stop MIDI"
    //% shim=midiPlayer::stop
    export function stop(): void {
    }

    /**
     * Returns true while actively playing.
     */
    //% block="is MIDI playing"
    //% shim=midiPlayer::playing
    export function playing(): boolean {
        return false
    }

    /**
     * Returns true while paused.
     */
    //% block="is MIDI paused"
    //% shim=midiPlayer::paused
    export function paused(): boolean {
        return false
    }

    /**
     * Total length of the loaded MIDI in seconds.
     */
    //% block="MIDI length (sec)"
    //% shim=midiPlayer::lengthSeconds
    export function lengthSeconds(): number {
        return 0
    }

    /**
     * Current playback position in seconds.
     */
    //% block="MIDI current second"
    //% shim=midiPlayer::currentSeconds
    export function currentSeconds(): number {
        return 0
    }

    /**
     * Playback progress percentage (0 to 100).
     */
    //% block="MIDI progress percent"
    //% shim=midiPlayer::progressPercent
    export function progressPercent(): number {
        return 0
    }

    /**
     * Call inside a forever loop to drive multi-track polyphonic playback.
     */
    //% block="update MIDI player"
    //% shim=midiPlayer::update
    export function update(): void {
    }
}
