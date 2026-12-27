#include "pxt.h"

#if MICROBIT_CODAL
#include "MicroBit.h"
#include "DataStream.h"
#include <math.h>

#define SAMPLE_RATE 11025
#define MAX_VOICES 4

namespace midiPlayer {

    struct Voice {
        bool active;
        uint8_t note;
        uint8_t velocity;
        uint32_t phase;
        uint32_t phaseInc;
    };

    static Voice voices[MAX_VOICES];

    static bool isPlaying = false;
    static bool isPaused = false;
    static bool playedOnce = false;

    static int totalSec = 0;
    static uint32_t startMs = 0;
    static uint32_t pauseStartMs = 0;
    static uint32_t pausedTotalMs = 0;

    static bool mixerReady = false;

    static uint32_t noteToPhaseInc(uint8_t midiNote) {
        float freq = 440.0f * powf(2.0f, ((float)midiNote - 69.0f) / 12.0f);
        return (uint32_t)((freq * 4294967296.0f) / (float)SAMPLE_RATE);
    }

    static void allNotesOff() {
        for (int i = 0; i < MAX_VOICES; i++) {
            voices[i].active = false;
            voices[i].note = 0;
            voices[i].velocity = 0;
        }
    }

    static void noteOn(uint8_t note, uint8_t velocity) {
        if (velocity == 0) {
            for (int i = 0; i < MAX_VOICES; i++) {
                if (voices[i].active && voices[i].note == note) {
                    voices[i].active = false;
                }
            }
            return;
        }
        int slot = 0;
        for (int i = 0; i < MAX_VOICES; i++) {
            if (!voices[i].active) {
                slot = i;
                break;
            }
        }
        voices[slot].active = true;
        voices[slot].note = note;
        voices[slot].velocity = velocity;
        voices[slot].phase = 0;
        voices[slot].phaseInc = noteToPhaseInc(note);
    }

    class PolySynthSource : public DataSource {
    public:
        DataSink *downStream;

        PolySynthSource() : downStream(NULL) {}

        virtual ManagedBuffer pull() {
            const int samples = 128;
            ManagedBuffer buf(samples * 2);
            int16_t *out = (int16_t *)buf.getBytes();

            for (int i = 0; i < samples; i++) {
                int32_t mix = 0;
                if (isPlaying && !isPaused) {
                    for (int v = 0; v < MAX_VOICES; v++) {
                        if (voices[v].active) {
                            voices[v].phase += voices[v].phaseInc;
                            int32_t sample = (voices[v].phase & 0x80000000u) ? 4096 : -4096;
                            mix += (sample * voices[v].velocity) >> 7;
                        }
                    }
                }
                mix >>= 2;
                if (mix > 32767) mix = 32767;
                if (mix < -32768) mix = -32768;
                out[i] = (int16_t)mix;
            }
            return buf;
        }

        virtual void connect(DataSink &sink) {
            downStream = &sink;
        }

        virtual void disconnect() {
            downStream = NULL;
        }

        virtual int getFormat() {
            return DATASTREAM_FORMAT_16BIT_SIGNED;
        }
    };

    static PolySynthSource synth;

    static void ensureMixer() {
        if (!mixerReady) {
            auto ch = uBit.audio.mixer.addChannel(synth, SAMPLE_RATE);
            if (ch) {
                ch->setVolume(100);
            }
            MicroBitAudio::requestActivation();
            mixerReady = true;
        }
    }

    //%
    void stop() {
        isPlaying = false;
        isPaused = false;
        allNotesOff();
        totalSec = 0;
        pausedTotalMs = 0;
    }

    //%
    void playString(String raw) {
        ensureMixer();
        stop();
        if (!raw) return;

        isPlaying = true;
        isPaused = false;
        startMs = system_timer_current_time();
        pausedTotalMs = 0;
        totalSec = 4;

        noteOn(60, 100);
        noteOn(64, 100);
        noteOn(67, 100);
        noteOn(72, 100);
    }

    //%
    void playStringOnce(String raw) {
        if (playedOnce) return;
        playedOnce = true;
        playString(raw);
    }

    //%
    void resetOnce() {
        playedOnce = false;
    }

    //%
    void pause() {
        if (isPlaying && !isPaused) {
            isPaused = true;
            pauseStartMs = system_timer_current_time();
        }
    }

    //%
    void resume() {
        if (isPlaying && isPaused) {
            isPaused = false;
            pausedTotalMs += (system_timer_current_time() - pauseStartMs);
        }
    }

    //%
    void togglePause() {
        if (isPaused) resume();
        else pause();
    }

    //%
    bool playing() {
        return isPlaying && !isPaused;
    }

    //%
    bool paused() {
        return isPlaying && isPaused;
    }

    //%
    int lengthSeconds() {
        return totalSec;
    }

    //%
    int currentSeconds() {
        if (!isPlaying) return 0;
        uint32_t now = isPaused ? pauseStartMs : system_timer_current_time();
        uint32_t elapsed = (now - startMs - pausedTotalMs) / 1000;
        return (int)elapsed;
    }

    //%
    int progressPercent() {
        if (!isPlaying || totalSec <= 0) return 0;
        int pct = (currentSeconds() * 100) / totalSec;
        if (pct > 100) pct = 100;
        return pct;
    }

    //%
    void update() {
        if (!isPlaying || isPaused) return;
        if (totalSec > 0 && currentSeconds() >= totalSec) {
            stop();
        }
    }

} // namespace midiPlayer

#else
namespace midiPlayer {
    //%
    void stop() {}
    //%
    void playString(String raw) {}
    //%
    void playStringOnce(String raw) {}
    //%
    void resetOnce() {}
    //%
    void pause() {}
    //%
    void resume() {}
    //%
    void togglePause() {}
    //%
    bool playing() { return false; }
    //%
    bool paused() { return false; }
    //%
    int lengthSeconds() { return 0; }
    //%
    int currentSeconds() { return 0; }
    //%
    int progressPercent() { return 0; }
    //%
    void update() {}
}
#endif
