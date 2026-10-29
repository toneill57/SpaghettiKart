// RED stub (FASE 1.7.1): decides nothing. Replaced by the implementation in the GREEN commit.
#include "OracleSetupRace.h"

bool oracle::StreamEquivalent(uint16_t a, uint16_t b) {
    return a == b;
}

oracle::SetupRaceDecision oracle::DecideSetupRace(const SetupRaceInput&) {
    return SetupRaceDecision{};
}

std::vector<uint32_t> oracle::SetupRaceIterations(const Recording&) {
    return {};
}

std::string oracle::FormatSetupRaceInfo(const Recording&) {
    return "";
}
