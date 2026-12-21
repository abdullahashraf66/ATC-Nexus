#pragma once

#include <string>
#include <vector>

namespace atc {

struct DecisionRecord {
    std::string id;
    double simTimeSec = 0.0;
    std::string problemDetected;
    std::string affectedEntity;
    std::string algorithmUsed;
    std::string decisionTaken;
    std::string reason;
    std::string alternativesConsidered;
    std::string result;
};

class DecisionExplainer {
public:
    void recordDecision(
        double simTimeSec,
        const std::string& problem,
        const std::string& entity,
        const std::string& algorithm,
        const std::string& decision,
        const std::string& reason,
        const std::string& alternatives,
        const std::string& result
    );

    const std::vector<DecisionRecord>& getDecisions() const { return records_; }
    void clear();

private:
    std::vector<DecisionRecord> records_;
    int nextId_ = 1;
};

} // namespace atc
