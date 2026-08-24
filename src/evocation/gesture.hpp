#pragma once
// Evocation — gesture geometry: the point list a recorded gesture is stored
// as, and every transform applied to it.
//
// This header deliberately does not include rack.hpp. A gesture is a list of
// (time, value) points and everything done to it — interpolating, normalising
// timing, sanitising a loaded patch, trimming silence off either end — is
// arithmetic on that list, so it can be exercised with no SDK and no engine:
// `make test-evocation`.
//
// That matters most for the two trims. Their guards are what stop a second
// press from re-trimming a gesture that is already trimmed, and the lead
// trim's confirmation window has hysteresis so one noisy sample cannot start
// and cancel it repeatedly. Neither is visible from reading the caller, and
// both are easy to break by accident.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace shapetaker {
namespace evocation {

// Deliberately an aggregate — no default member initialisers — so it can be
// brace-initialised as {x, y, time}. Every construction site below sets all
// three fields.
struct Point {
    float x;     // normalized position 0-1 (kept equal to time)
    float y;     // normalized amplitude 0-1
    float time;  // normalized time 0-1
};

using PointList = std::vector<Point>;

inline float clamp01(float v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

// Catmull-Rom through the recorded points, clamped to the 0-1 amplitude range.
// Phases before the first point hold its value; phases past the last hold the
// last. A zero-width span returns the later point rather than dividing by it.
inline float interpolate(float phase, const PointList& points)
{
    if (points.empty()) return 0.f;
    if (points.size() == 1) return points[0].y;

    phase = clamp01(phase);
    if (phase <= points[0].time)
        return points[0].y;

    for (size_t i = 0; i < points.size() - 1; i++) {
        if (phase >= points[i].time && phase <= points[i + 1].time) {
            float timeSpan = points[i + 1].time - points[i].time;
            if (timeSpan <= 1e-6f)
                return points[i + 1].y;

            float t = clamp01((phase - points[i].time) / timeSpan);
            float y0 = points[(i > 0) ? i - 1 : i].y;
            float y1 = points[i].y;
            float y2 = points[i + 1].y;
            float y3 = points[(i + 2 < points.size()) ? i + 2 : i + 1].y;
            float t2 = t * t;
            float t3 = t2 * t;
            float value = 0.5f * ((2.f * y1) +
                (-y0 + y2) * t +
                (2.f * y0 - 5.f * y1 + 4.f * y2 - y3) * t2 +
                (-y0 + 3.f * y1 - 3.f * y2 + y3) * t3);
            return clamp01(value);
        }
    }

    return points.back().y;
}

// Fills `table` by sampling the point list, and returns the peak value found.
// The two endpoints are written from the points directly rather than sampled,
// so a gesture always starts and ends exactly where it was recorded.
inline float buildTable(const PointList& points, float* table, int size)
{
    if (size <= 0) return 0.f;
    if (points.empty()) {
        for (int i = 0; i < size; ++i) table[i] = 0.f;
        return 0.f;
    }
    if (points.size() == 1) {
        float value = clamp01(points[0].y);
        for (int i = 0; i < size; ++i) table[i] = value;
        return value;
    }

    float peak = 0.f;
    for (int i = 0; i < size; ++i) {
        float phase = (float)i / (float)(size - 1);
        table[i] = interpolate(phase, points);
        peak = std::max(peak, table[i]);
    }
    table[0] = clamp01(points.front().y);
    table[size - 1] = clamp01(points.back().y);
    return std::max(peak, std::max(table[0], table[size - 1]));
}

// Drops points that sit in a flat run, then rescales what is left so the
// gesture spans exactly 0..1 in time. Time is forced monotonic on the way
// through: a recording that stalled must not step backwards.
inline void normalizeTiming(PointList& points)
{
    if (points.size() < 2) return;

    // Remove consecutive duplicate Y values to eliminate "flat" sections.
    // Keep first and last points always.
    PointList filtered;
    filtered.reserve(points.size());
    filtered.push_back(points[0]);

    const float minYDelta = 0.002f;  // 0.2% threshold for finer gesture detail
    for (size_t i = 1; i < points.size() - 1; i++) {
        float prevY = filtered.back().y;
        float currY = points[i].y;
        float nextY = points[i + 1].y;
        if (std::fabs(currY - prevY) > minYDelta || std::fabs(nextY - currY) > minYDelta)
            filtered.push_back(points[i]);
    }
    filtered.push_back(points.back());
    points = filtered;

    if (points.size() < 2) return;

    float startTime = points.front().time;
    float endTime = points.back().time;
    float rawRange = endTime - startTime;
    if (rawRange <= 1e-5f) {
        float denom = std::max((float)points.size() - 1.f, 1.f);
        for (size_t i = 0; i < points.size(); ++i) {
            float normalized = clamp01((float)i / denom);
            points[i].time = normalized;
            points[i].x = normalized;
            points[i].y = clamp01(points[i].y);
        }
    } else {
        float lastValue = 0.f;
        for (size_t i = 0; i < points.size(); i++) {
            float normalized = clamp01((points[i].time - startTime) / rawRange);
            if (i > 0)
                normalized = std::max(normalized, lastValue);
            points[i].time = normalized;
            points[i].x = normalized;
            points[i].y = clamp01(points[i].y);
            lastValue = normalized;
        }
    }

    points.front().time = 0.f;
    points.front().x = 0.f;
    points.back().time = 1.f;
    points.back().x = 1.f;
}

// Makes an arbitrary point list safe to interpolate: drops non-finite entries,
// clamps into range, and forces time monotonic. Run over anything loaded from
// a patch file before it reaches the audio thread.
inline void sanitize(PointList& points)
{
    if (points.empty()) return;

    PointList sanitized;
    sanitized.reserve(points.size());

    float lastTime = 0.f;
    bool hasLast = false;
    for (const Point& rawPoint : points) {
        if (!std::isfinite(rawPoint.time) || !std::isfinite(rawPoint.y))
            continue;

        Point point;
        point.time = clamp01(rawPoint.time);
        if (hasLast)
            point.time = std::max(point.time, lastTime);
        point.x = point.time;
        point.y = clamp01(rawPoint.y);

        sanitized.push_back(point);
        lastTime = point.time;
        hasLast = true;
    }

    points = std::move(sanitized);
}

// Earliest phase whose recorded value is closest to `target`. Stops once the
// gesture has fallen below the target, so a contour that crosses the same
// value several times reports the first crossing rather than the best one.
inline float findPhaseForValue(const PointList& points, float target)
{
    if (points.empty()) return 0.f;

    float bestPhase = 0.f;
    float bestDiff = std::fabs(points[0].y - target);
    for (size_t i = 0; i < points.size(); i++) {
        float diff = std::fabs(points[i].y - target);
        if (diff < bestDiff) {
            bestDiff = diff;
            bestPhase = points[i].time;
        }
        if (points[i].y < target && i > 0)
            break;
    }
    return bestPhase;
}

// Normalized time of the first sustained activity, or -1 if the gesture never
// settles above the threshold for long enough.
//
// Two thresholds, not one: `activityThreshold` starts a candidate and the
// lower `holdThreshold` cancels it. Without that hysteresis a single noisy
// sample around the threshold restarts the confirmation window over and over
// and a real onset is never confirmed.
//
// `table` may be null, in which case the points are interpolated directly.
inline float findLeadStartTime(const PointList& points, const float* table, int tableSize,
                               float duration, float activityThreshold,
                               float holdThreshold, float confirmSeconds)
{
    if (tableSize < 2) return -1.f;
    duration = std::max(duration, 1e-3f);

    int candidateStart = -1;
    for (int sample = 0; sample < tableSize; ++sample) {
        float phase = (float)sample / (float)(tableSize - 1);
        float value = table ? table[sample] : interpolate(phase, points);

        if (candidateStart < 0) {
            if (value >= activityThreshold)
                candidateStart = sample;
            continue;
        }
        if (value < holdThreshold) {
            candidateStart = -1;
            continue;
        }
        float confirmedTime = (float)(sample - candidateStart) / (float)(tableSize - 1) * duration;
        if (confirmedTime >= confirmSeconds)
            return (float)candidateStart / (float)(tableSize - 1);
    }
    return -1.f;
}

// Rebuilds `points` to begin at `firstTime`, rescaled to fill 0..1. Returns
// the fraction of the original duration that survives, or 0 if the trim would
// not leave a usable gesture.
//
// The result keeps a 0 V guard point at time 0 and puts the threshold crossing
// at `minPositive` immediately after it. That guard is why the caller must
// also enforce a minimum real-time lead: without it, the guard interval itself
// looks like fresh leading silence and every press trims a little more.
inline float trimLead(PointList& points, float firstTime, float minPositive)
{
    if (points.size() < 2) return 0.f;
    if (firstTime < 0.f || firstTime >= 1.f) return 0.f;

    float remaining = 1.f - firstTime;
    if (remaining <= 1e-5f) return 0.f;

    PointList trimmed;
    trimmed.reserve(points.size() + 2);
    trimmed.push_back({0.f, 0.f, 0.f});

    // Preserve the precise threshold crossing even when the recorded point
    // vector is sparse around it.
    float firstValue = interpolate(firstTime, points);
    trimmed.push_back({minPositive, firstValue, minPositive});

    for (size_t i = 0; i < points.size(); ++i) {
        if (points[i].time <= firstTime)
            continue;
        Point point = points[i];
        float shifted = clamp01((point.time - firstTime) / remaining);
        if (shifted <= minPositive)
            continue;
        point.time = shifted;
        point.x = shifted;
        point.y = clamp01(point.y);
        trimmed.push_back(point);
    }

    if (trimmed.size() < 3) return 0.f;

    points = std::move(trimmed);
    normalizeTiming(points);
    return remaining;
}

// Rebuilds `points` to end at the last point above `threshold`, rescaled to
// fill 0..1. Returns the fraction of the original duration that survives, or 0
// if there is nothing to trim.
//
// A completed trim leaves the final active point at 1.0 followed by a 0 V
// guard point, so the interval check below is what makes a second press report
// "no trim" instead of shaving the guard off and claiming success.
inline float trimTail(PointList& points, float threshold, float minPositive)
{
    if (points.size() < 2) return 0.f;

    ptrdiff_t lastIdx = (ptrdiff_t)points.size() - 1;
    while (lastIdx >= 0 && points[(size_t)lastIdx].y <= threshold)
        --lastIdx;
    if (lastIdx < 1) return 0.f;

    float lastTime = points[(size_t)lastIdx].time;
    lastTime = std::max(minPositive, std::min(lastTime, 1.f));
    if (!(lastTime > 0.f && lastTime < 1.f - minPositive)) return 0.f;

    PointList trimmed;
    trimmed.reserve((size_t)lastIdx + 2);
    for (size_t i = 0; i <= (size_t)lastIdx; ++i) {
        Point point = points[i];
        float scaled = lastTime <= 1e-6f ? 0.f : point.time / lastTime;
        scaled = clamp01(scaled);
        if (i == (size_t)lastIdx)
            scaled = 1.f;
        point.time = scaled;
        point.x = scaled;
        point.y = clamp01(point.y);
        trimmed.push_back(point);
    }

    if (trimmed.back().y > threshold)
        trimmed.push_back({1.f, 0.f, 1.f});
    else
        trimmed.back().y = 0.f;

    points = std::move(trimmed);
    normalizeTiming(points);
    return lastTime;
}

} // namespace evocation
} // namespace shapetaker
