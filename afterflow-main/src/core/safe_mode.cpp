#include "core/afterflow.hpp"

#include <Geode/modify/GJGameLevel.hpp>

using namespace geode::prelude;

namespace afterflow {

bool safeModeOn() {
    return Mod::get()->getSavedValue<bool>("safe-mode", false);
}

void setSafeMode(bool enabled) {
    Mod::get()->setSavedValue<bool>("safe-mode", enabled);
}

char const* safeModeText() {
    return safeModeOn() ? "safe mode on" : "safe mode off";
}

}

class $modify(AfterflowSafeLevel, GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChallenge) {
        if (afterflow::safeModeOn()) {
            return;
        }
        GJGameLevel::savePercentage(percent, isPracticeMode, clicks, attempts, isChallenge);
    }
};
