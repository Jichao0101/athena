#pragma once

#include "../r1/version.h"
#include "../r1/event_review.h"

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



