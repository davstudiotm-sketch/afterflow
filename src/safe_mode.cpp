#include "afterflow.hpp"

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
