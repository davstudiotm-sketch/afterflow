#include "core/afterflow.hpp"
#include <algorithm>

using namespace geode::prelude;

namespace afterflow {

FrameGuard frameGuard;

bool perfProtectionOn() {
    return Mod::get()->getSettingValue<bool>("perf-protection");
}

void sampleFrameGuard() {
    auto const now = std::chrono::steady_clock::now();
    if (now - frameGuard.lastSample < std::chrono::milliseconds(3)) {
        return;
    }
    frameGuard.lastSample = now;
    if (!perfProtectionOn()) {
        frameGuard.lateness = 1.0;
        frameGuard.scale = 1.0;
        return;
    }
    auto* cocosDirector = CCDirector::get();
    if (!cocosDirector) {
        return;
    }
    double interval = cocosDirector->getAnimationInterval() * 1000.0;
    if (!(interval > 1.0 && interval < 100.0)) {
        interval = 16.6;
    }
    double const frameMilliseconds = cocosDirector->getDeltaTime() * 1000.0;
    if (!(frameMilliseconds > 0.0) || frameMilliseconds > 1000.0) {
        return;
    }
    frameGuard.lateness = frameGuard.lateness * 0.9 + (frameMilliseconds / interval) * 0.1;
    double const target = frameGuard.lateness <= 1.15
        ? 1.0
        : std::clamp(1.15 / frameGuard.lateness, 0.35, 1.0);
    frameGuard.scale = target < frameGuard.scale ? target : std::min(1.0, frameGuard.scale + 0.01);
}

}
