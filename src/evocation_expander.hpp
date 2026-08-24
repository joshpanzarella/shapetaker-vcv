#pragma once

#include <cstdint>

namespace shapetaker {

// Evocation and Recollect exchange fixed lookup tables rather than point
// vectors. This keeps their DSP boundary simple and lets the expander perform
// non-destructive transforms without exposing either module's implementation.
static constexpr int EVOCATION_EXPANDER_TABLE_SIZE = 2048;
static constexpr int EVOCATION_EXPANDER_MAX_CHANNELS = 16;
static constexpr std::uint32_t EVOCATION_TO_RECOLLECT_MAGIC = 0x45564f43u; // EVOC
static constexpr std::uint32_t RECOLLECT_TO_EVOCATION_MAGIC = 0x5245434fu; // RECO

struct EvocationToRecollectMessage {
    std::uint32_t magic = EVOCATION_TO_RECOLLECT_MAGIC;
    std::uint32_t gestureRevision = 0;
    // Whether this revision is a freshly recorded take, as opposed to an edit
    // of the take already there (a lead/tail trim). Recollect cannot tell
    // the two apart from the revision number alone, and it must: a new take
    // goes to the selected memory and may advance the selection, while a trim
    // has to go back to whichever memory received the take it is trimming.
    std::uint32_t gestureIsNewTake = 0;
    std::uint32_t hasGesture = 0;
    // Whether the parent is in ADSR mode, which is NOT the same question as
    // hasGesture == 0. Recollect is inert in ADSR — it neither captures nor
    // feeds playback — and it dims its screen to say so. hasGesture is also 0
    // in Gesture mode before anything has been recorded, which is a perfectly
    // live state, so the two cannot share a flag.
    std::uint32_t parentInAdsrMode = 0;
    std::uint32_t oledTheme = 0;
    std::uint32_t playbackChannels = 1;
    float duration = 2.f;
    float playbackPhase[EVOCATION_EXPANDER_MAX_CHANNELS] = {};
    std::uint32_t playbackActive[EVOCATION_EXPANDER_MAX_CHANNELS] = {};
    float table[EVOCATION_EXPANDER_TABLE_SIZE] = {};
};

struct RecollectToEvocationMessage {
    std::uint32_t magic = RECOLLECT_TO_EVOCATION_MAGIC;
    std::uint32_t contentRevision = 0;
    std::uint32_t active = 0;
    std::uint32_t validA = 0;
    std::uint32_t validB = 0;
    std::uint32_t selectedMemory = 0;
    // Where the NEXT take will land, which is not the memory on screen once a
    // capture has advanced it. Evocation's RECORDING readout must name this
    // one; naming the selection would announce the take you have already made.
    std::uint32_t armedMemory = 0;
    float morph = 0.f;
    float durationA = 2.f;
    float durationB = 2.f;
    float peakA = 1.f;
    float peakB = 1.f;
    float tableA[EVOCATION_EXPANDER_TABLE_SIZE] = {};
    float tableB[EVOCATION_EXPANDER_TABLE_SIZE] = {};
};

} // namespace shapetaker
