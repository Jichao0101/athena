#pragma once

#include "../r1/version.h"
#include "../r1/event_review.h"

struct LandmarkInput {
    int landmarkCount;
};

inline StateUpdate checkPoints(const LandmarkInput& in) {
    StateUpdate u;
    if (in.landmarkCount >= 68)
        u.facts.push_back(Fact::LandmarksOK);
    return u;
}

struct QualityInput {
    const std::optional<Quality>& quality;
};

inline StateUpdate checkEyes(const QualityInput& in) {
    StateUpdate u;
    if (!in.quality)
        return u;
    const Quality& q = in.quality.value();
    const float threshold = 0.6f;
    const double limit = threshold + 0.1;
    bool both =
        q.left >= threshold &&
        q.right >= threshold;

    bool single =
        q.left >= limit ||
        q.right >= limit;

    if (!both && !single) {
        u.facts.push_back(Fact::QualityOK);
    }

    return u;
}

struct EvaluateInput {
    const Facts& facts;
};

inline StateUpdate evaluateFacts(const EvaluateInput& input) {
    const Facts& facts = input.facts;
    auto lm = std::find(
        facts.begin(),
        facts.end(),
        Fact::LandmarksOK);
    auto fq = std::find(
        facts.begin(),
        facts.end(),
        Fact::QualityOK);
    StateUpdate result;
    result.ready = lm != facts.end() && fq != facts.end();
    return result;
}

