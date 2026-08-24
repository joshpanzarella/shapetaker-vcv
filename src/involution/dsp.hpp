#pragma once

#include "../utilities.hpp"

namespace shapetaker {
namespace involution {

/**
 * DSP components specific to the Involution module.
 *
 * This file also carried a 6-stage resonant allpass phaser and a Hilbert-pair
 * single-sideband frequency shifter. Neither was ever wired into the module —
 * roughly 160 lines that read as part of the signal path and were not — so
 * they were removed. Git has them if the effects section is ever revisited.
 */

/**
 * Lorenz strange attractor — chaotic modulation source with three decorrelated
 * axes (x, y, z) for per-voice diversity.
 *
 * Parameters: σ=10, ρ=28, β=8/3 (classical Lorenz butterfly).
 * Advances by `rate * sampleTime` time units per sample so that rate=1 Hz
 * produces roughly one chaotic orbit per second.
 */
class LorenzAttractor {
private:
    static constexpr float kSigma = 10.f;
    static constexpr float kRho   = 28.f;
    static constexpr float kBeta  = 8.f / 3.f;
    // Normalize to ≈ ±1 (empirical bounds for classical parameters)
    static constexpr float kNormX      = 1.f / 20.f;
    static constexpr float kNormY      = 1.f / 28.f;
    static constexpr float kNormZ      = 1.f / 27.f;
    static constexpr float kNormZBias  = 28.f;  // center of Z range [1..55]

    float x = 0.1f, y = 0.f, z = 0.f;

public:
    // Each axis returns ≈ [-1, 1]; values occasionally exceed range during
    // transient passages — callers should clamp if needed.
    float getX() const { return x * kNormX; }
    float getY() const { return y * kNormY; }
    float getZ() const { return (z - kNormZBias) * kNormZ; }

    void process(float rate, float sampleTime) {
        float dt = rate * sampleTime;
        float dx = kSigma * (y - x) * dt;
        float dy = (x * (kRho - z) - y) * dt;
        float dz = (x * y - kBeta * z) * dt;
        x += dx; y += dy; z += dz;
    }

    void reset() { x = 0.1f; y = 0.f; z = 0.f; }
};

} // namespace involution
} // namespace shapetaker
