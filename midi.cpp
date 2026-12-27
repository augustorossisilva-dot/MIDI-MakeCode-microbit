#include "pxt.h"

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
