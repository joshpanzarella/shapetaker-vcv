#pragma once

namespace shapetaker {
namespace evocation {

// Trigger protection applies only to a loop that is currently traversing its
// contour. Idle lanes and lanes already leaving the contour through their Gate
// release still need the trigger so mixed loop/one-shot patches remain useful.
inline bool shouldRestartGestureLane(bool restartActiveLoops,
                                     bool loopEnabled,
                                     bool active,
                                     bool releaseActive) {
    return restartActiveLoops || !loopEnabled || !active || releaseActive;
}

} // namespace evocation
} // namespace shapetaker
