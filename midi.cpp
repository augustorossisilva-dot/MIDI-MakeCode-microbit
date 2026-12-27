#include "pxt.h"
#include "MicroBit.h"
#include "DataStream.h"
#include <math.h>

#if MICROBIT_CODAL

namespace midiPlayer {

    // ---------------------------------------------------------
    // 1. REAL 4-VOICE POLYPHONIC SOFTWARE SYNTHESIZER (CODAL)
    // ---------------------------------------------------------
    static const int NUM_VOICES = 4;
    static const int SAMPLE_RATE = 11025; // Clean, lightweight for V2 CPU

    struct Voice {
        bool active;
        int note;
        int velocity;
        uint32_t phase;
        uint32_t phaseInc;
        float env; // simple decay envelope so notes sound like keys/plucks
    };

    class PolySynthSource : public DataSource {
    public:
        Voice voices[NUM_VOICES];
        DataSink *downstream;
        bool initialized;

        PolySynthSource() : downstream(NULL), initialized(false) {
            for (int i = 0; i < NUM_VOICES; i++) {
                voices[i].active = false;
                voices[i].note = -1;
                voices[i].velocity = 0;
                voices[i].phase = 0;
                voices[i].phaseInc = 0;
                voices[i].env = 0.0f;
            }
        }

        void connect(DataSink &sink) override {
            downstream = &sink;
        }

        int getFormat() override {
            return DATASTREAM_FORMAT_8BIT_UNSIGNED;
        }

        int setFormat(int format) override {
            return format == DATASTREAM_FORMAT_8BIT_UNSIGNED ? DEVICE_OK : DEVICE_NOT_SUPPORTED;
        }

        void noteOn(int note, int vel) {
            // Reuse voice if note is already active
            int target = -1;
            for (int i = 0; i < NUM_VOICES; i++) {
                if (voices[i].active && voices[i].note == note) {
                    target = i;
                    break;
                }
            }
            // Otherwise find a free voice
            if (target < 0) {
                for (int i = 0; i < NUM_VOICES; i++) {
                    if (!voices[i].active) {
                        target = i;
                        break;
                    }
                }
            }
            // If all 4 voices are busy, steal voice 0
            if (target < 0) target = 0;

            float freq = 440.0f * powf(2.0f, (note - 69) / 12.0f);
            voices[target].active = true;
            voices[target].note = note;
            voices[target].velocity = vel;
            voices[target].phase = 0;
            voices[target].phaseInc = (uint32_t)((freq * 4294967296.0f) / (float)SAMPLE_RATE);
            voices[target].env = (float)vel / 127.0f;
        }

        void noteOff(int note) {
            for (int i = 0; i < NUM_VOICES; i++) {
                if (voices[i].active && voices[i].note == note) {
                    voices[i].active = false;
                    voices[i].note = -1;
                    voices[i].env = 0.0f;
                }
            }
        }

        void stopAll() {
            for (int i = 0; i < NUM_VOICES; i++) {
                voices[i].active = false;
                voices[i].note = -1;
                voices[i].env = 0.0f;
            }
        }

        ManagedBuffer pull() override {
            const int bufLen = 128;
            ManagedBuffer out(bufLen);
            uint8_t *dst = out.getBytes();

            for (int s = 0; s < bufLen; s++) {
                float mix = 0.0f;
                int activeCount = 0;

                for (int i = 0; i < NUM_VOICES; i++) {
                    if (!voices[i].active) continue;
                    activeCount++;

                    // Triangle wave for a much warmer, MIDI-like tone than raw square waves
                    uint32_t p = voices[i].phase;
                    int32_t tri = (int32_t)(p >> 23) - 256; // -256..255
                    if (tri > 127) tri = 255 - tri;
                    if (tri < -128) tri = -255 - tri;

                    mix += ((float)tri / 128.0f) * voices[i].env;
                    voices[i].phase += voices[i].phaseInc;

                    // Gentle decay envelope
                    voices[i].env *= 0.9997f;
                }

                // Scale mix down by number of voices so chords never clip/distort
                if (activeCount > 0) {
                    mix *= (0.45f / sqrtf((float)activeCount));
                }

                int sample = 128 + (int)(mix * 110.0f);
                if (sample < 0) sample = 0;
                if (sample > 255) sample = 255;
                dst[s] = (uint8_t)sample;
            }

            if (downstream) {
                downstream->pullRequest();
            }
            return out;
        }
    };

    static PolySynthSource *synth = NULL;
    static MixerChannel *mixerCh = NULL;

    static void ensureSynth() {
        if (!synth) {
            synth = new PolySynthSource();
            uBit.audio.enable();
            mixerCh = uBit.audio.mixer.addChannel(*synth, SAMPLE_RATE, 255);
            synth->initialized = true;
        }
    }

    // ---------------------------------------------------------
    // 2. MULTI-TRACK MIDI PARSER & STATE MACHINE (NO STL)
    // ---------------------------------------------------------
    struct TrackState {
        int start;
        int end;
        int pos;
        int runningStatus;
        uint32_t nextTick;
        bool done;
    };

    static const int MAX_TRACKS = 16;
    static ManagedBuffer midiBuf;
    static TrackState tracks[MAX_TRACKS];
    static int trackCount = 0;
    static int ticksPerQuarter = 480;
    static uint32_t tempoUsPerQuarter = 500000;

    static bool isPlaying = false;
    static bool isPaused = false;
    static bool hasPlayed = false;

    static uint32_t totalDurationMs = 0;
    static uint32_t elapsedMs = 0;
    static float currentTick = 0.0f;
    static uint32_t lastUpdateMs = 0;
    static uint32_t pausedAtMs = 0;

    static int readU16BE(const uint8_t *b, int off) {
        return (b[off] << 8) | b[off + 1];
    }

    static uint32_t readU32BE(const uint8_t *b, int off) {
        return ((uint32_t)b[off] << 24) |
               ((uint32_t)b[off + 1] << 16) |
               ((uint32_t)b[off + 2] << 8) |
               (uint32_t)b[off + 3];
    }

    static uint32_t readVarLen(const uint8_t *b, int end, int &pos) {
        uint32_t val = 0;
        uint8_t byte = 0;
        do {
            if (pos >= end) return val;
            byte = b[pos++];
            val = (val << 7) | (byte & 0x7F);
        } while ((byte & 0x80) != 0);
        return val;
    }

    static uint32_t estimateTrackMs(const uint8_t *b, int start, int end) {
        int p = start;
        int rs = 0;
        uint32_t tempo = 500000;
        float totalMs = 0.0f;

        while (p < end) {
            uint32_t delta = readVarLen(b, end, p);
            if (delta > 0) {
                totalMs += ((float)delta * (float)tempo) / ((float)ticksPerQuarter * 1000.0f);
            }
            if (p >= end) break;

            uint8_t status = b[p];
            if (status >= 0x80) {
                p++;
                if (status < 0xF0) rs = status;
            } else {
                status = rs;
            }

            uint8_t eventType = status & 0xF0;
            if (eventType == 0x80 || eventType == 0x90 || eventType == 0xA0 || eventType == 0xB0 || eventType == 0xE0) {
                p += 2;
            } else if (eventType == 0xC0 || eventType == 0xD0) {
                p += 1;
            } else if (status == 0xFF) {
                uint8_t metaType = b[p++];
                uint32_t len = readVarLen(b, end, p);
                if (metaType == 0x51 && len == 3 && p + 2 < end) {
                    tempo = ((uint32_t)b[p] << 16) | ((uint32_t)b[p + 1] << 8) | b[p + 2];
                } else if (metaType == 0x2F) {
                    break;
                }
                p += len;
            } else if (status == 0xF0 || status == 0xF7) {
                uint32_t len = readVarLen(b, end, p);
                p += len;
            }
        }
        return (uint32_t)totalMs;
    }

    //%
    void stop() {
        isPlaying = false;
        isPaused = false;
        elapsedMs = 0;
        currentTick = 0.0f;
        if (synth) synth->stopAll();
    }

    //%
    void playString(String raw) {
        if (!raw) return;
        ensureSynth();
        stop();

        int len = raw->getLength();
        if (len < 14) return;

        midiBuf = ManagedBuffer(len);
        uint8_t *dst = midiBuf.getBytes();
        const char *src = raw->getUTF8Data();
        for (int i = 0; i < len; i++) {
            dst[i] = (uint8_t)src[i];
        }

        // Verify "MThd" header
        if (dst[0] != 0x4D || dst[1] != 0x54 || dst[2] != 0x68 || dst[3] != 0x64) return;

        ticksPerQuarter = readU16BE(dst, 12);
        if (ticksPerQuarter <= 0) ticksPerQuarter = 480;
        tempoUsPerQuarter = 500000;
        trackCount = 0;

        int off = 14;
        uint32_t maxMs = 0;
        while (off + 8 <= len) {
            bool isMTrk = (dst[off] == 0x4D && dst[off + 1] == 0x54 &&
                           dst[off + 2] == 0x72 && dst[off + 3] == 0x6B);
            uint32_t chunkLen = readU32BE(dst, off + 4);
            off += 8;
            if (isMTrk && trackCount < MAX_TRACKS) {
                int start = off;
                int end = off + (int)chunkLen;
                if (end > len) end = len;
                int p = start;
                uint32_t firstDelta = readVarLen(dst, end, p);
                TrackState ts = { start, end, p, 0, firstDelta, false };
                tracks[trackCount++] = ts;
                uint32_t dMs = estimateTrackMs(dst, start, end);
                if (dMs > maxMs) maxMs = dMs;
            }
            off += (int)chunkLen;
        }

        if (trackCount == 0) return;

        totalDurationMs = maxMs;
        elapsedMs = 0;
        currentTick = 0.0f;
        isPaused = false;
        isPlaying = true;
        hasPlayed = true;
        lastUpdateMs = uBit.systemTime();
    }

    //%
    void playStringOnce(String raw) {
        if (hasPlayed) return;
        playString(raw);
    }

    //%
    void resetOnce() {
        hasPlayed = false;
    }

    //%
    void pause() {
        if (!isPlaying || isPaused) return;
        isPaused = true;
        pausedAtMs = uBit.systemTime();
        if (synth) synth->stopAll();
    }

    //%
    void resume() {
        if (!isPlaying || !isPaused) return;
        uint32_t pausedDur = uBit.systemTime() - pausedAtMs;
        lastUpdateMs += pausedDur;
        isPaused = false;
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
        return isPaused;
    }

    //%
    int lengthSeconds() {
        return (int)(totalDurationMs / 1000);
    }

    //%
    int currentSeconds() {
        return (int)(elapsedMs / 1000);
    }

    //%
    int progressPercent() {
        if (totalDurationMs == 0) return 0;
        int pct = (int)((elapsedMs * 100) / totalDurationMs);
        if (pct < 0) return 0;
        if (pct > 100) return 100;
        return pct;
    }

    //%
    void update() {
        if (!isPlaying || isPaused || midiBuf.length() == 0) return;

        uint32_t now = uBit.systemTime();
        uint32_t dtMs = now - lastUpdateMs;
        if (dtMs > 0) {
            lastUpdateMs = now;
            elapsedMs += dtMs;
            currentTick += ((float)dtMs * (float)ticksPerQuarter * 1000.0f) / (float)tempoUsPerQuarter;
        }

        const uint8_t *b = midiBuf.getBytes();
        bool anyActive = false;

        for (int t = 0; t < trackCount; t++) {
            TrackState &tr = tracks[t];
            if (tr.done) continue;
            anyActive = true;

            while (!tr.done && currentTick >= (float)tr.nextTick) {
                if (tr.pos >= tr.end) {
                    tr.done = true;
                    break;
                }

                uint8_t status = b[tr.pos];
                if (status >= 0x80) {
                    tr.pos++;
                    if (status < 0xF0) tr.runningStatus = status;
                } else {
                    status = tr.runningStatus;
                }

                uint8_t eventType = status & 0xF0;
                uint8_t channel = status & 0x0F;

                if (eventType == 0x90) { // Note On
                    int note = b[tr.pos++];
                    int vel = b[tr.pos++];
                    if (channel != 9 && synth) { // skip drum channel 10
                        if (vel > 0) synth->noteOn(note, vel);
                        else synth->noteOff(note);
                    }
                } else if (eventType == 0x80) { // Note Off
                    int note = b[tr.pos++];
                    tr.pos++;
                    if (channel != 9 && synth) synth->noteOff(note);
                } else if (eventType == 0xC0 || eventType == 0xD0) {
                    tr.pos += 1;
                } else if (eventType == 0xA0 || eventType == 0xB0 || eventType == 0xE0) {
                    tr.pos += 2;
                } else if (status == 0xFF) {
                    uint8_t metaType = b[tr.pos++];
                    uint32_t len = readVarLen(b, tr.end, tr.pos);
                    if (metaType == 0x51 && len == 3 && tr.pos + 2 < tr.end) {
                        tempoUsPerQuarter = ((uint32_t)b[tr.pos] << 16) |
                                            ((uint32_t)b[tr.pos + 1] << 8) |
                                            b[tr.pos + 2];
                    } else if (metaType == 0x2F) {
                        tr.done = true;
                        break;
                    }
                    tr.pos += len;
                } else if (status == 0xF0 || status == 0xF7) {
                    uint32_t len = readVarLen(b, tr.end, tr.pos);
                    tr.pos += len;
                }

                if (tr.pos < tr.end && !tr.done) {
                    tr.nextTick += readVarLen(b, tr.end, tr.pos);
                } else {
                    tr.done = true;
                }
            }
        }

        if (!anyActive) {
            stop();
        }
    }
}

#endif
