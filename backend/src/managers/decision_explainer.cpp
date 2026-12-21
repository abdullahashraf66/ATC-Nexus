#include "managers/decision_explainer.h"

using namespace std;

namespace atc {

void DecisionExplainer::recordDecision(
    double simTimeSec,
    const string& problem,
    const string& entity,
    const string& algorithm,
    const string& decision,
    const string& reason,
    const string& alternatives,
    const string& result
) {
    DecisionRecord rec;
    rec.id = "DEC-" + to_string(nextId_++);
    rec.simTimeSec = simTimeSec;
    rec.problemDetected = problem;
    rec.affectedEntity = entity;
    rec.algorithmUsed = algorithm;
    rec.decisionTaken = decision;
    rec.reason = reason;
    rec.alternativesConsidered = alternatives;
    rec.result = result;

    records_.push_back(rec);
    if (records_.size() > 250) {
        records_.erase(records_.begin());
    }
}

void DecisionExplainer::clear() {
    records_.clear();
    nextId_ = 1;
}

} // namespace atc
