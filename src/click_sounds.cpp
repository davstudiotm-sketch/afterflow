#include "afterflow.hpp"
#include <Geode/utils/cocos.hpp>
#include <algorithm>
#include <unordered_map>

using namespace geode::prelude;

namespace afterflow {

std::chrono::steady_clock::time_point g_silentUntil;

bool clickSoundOn() {
    return Mod::get()->getSettingValue<bool>("click-sound-enabled");
}

char const* clickSoundText() {
    return clickSoundOn() ? "click sound on" : "click sound off";
}

int clickSoundChoice() {
    return std::clamp(static_cast<int>(Mod::get()->getSettingValue<int64_t>("click-sound")), 1, SOUND_VARIANTS * 2);
}

float clickSoundVolume() {
    return std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("click-sound-volume")), 0.f, SOUND_VOLUME_MAX);
}

bool clickReleaseOn() {
    return Mod::get()->getSettingValue<bool>("click-sound-release");
}

std::string clickSoundBaseName(bool touchSet, int variant, bool hot, bool release) {
    std::string name = touchSet ? "afterflow-touch-" : "afterflow-pc-";
    if (variant < 10) {
        name += "0";
    }
    name += std::to_string(variant);
    if (release) {
        name += "-up";
    }
    if (hot) {
        name += "-hot";
    }
    return name + ".wav";
}

std::string resolveSoundFile(std::string const& name) {
    std::string const prefixed = std::string(Mod::get()->getID()) + "/" + name;
    if (geode::cocos::fileExistsInSearchPaths(prefixed.c_str())) {
        return std::string(CCFileUtils::sharedFileUtils()->fullPathForFilename(prefixed.c_str(), false));
    }
    return std::string();
}

std::string clickSoundPath(bool touchSet, int variant, bool hot, bool release) {
    static std::unordered_map<int, std::string> cache;
    int const key = (touchSet ? 1000 : 0) + variant * 4 + (hot ? 1 : 0) + (release ? 2 : 0);
    auto const found = cache.find(key);
    if (found != cache.end() && !found->second.empty()) {
        return found->second;
    }
    std::string chosen = resolveSoundFile(clickSoundBaseName(touchSet, variant, hot, release));
    if (chosen.empty() && hot) {
        chosen = resolveSoundFile(clickSoundBaseName(touchSet, variant, false, release));
    }
    if (chosen.empty() && release) {
        chosen = resolveSoundFile(clickSoundBaseName(touchSet, variant, hot, false));
    }
    if (chosen.empty()) {
        chosen = resolveSoundFile("afterflow-click.wav");
    }
    cache[key] = chosen;
    return chosen;
}

void playSoundVariant(bool touchSet, int variant, float volume, bool release) {
    try {
        auto* audioEngine = FMODAudioEngine::sharedEngine();
        if (!audioEngine || volume <= 0.f) {
            return;
        }
        bool const boosted = volume > 1.f;
        std::string const soundPath = clickSoundPath(touchSet, variant, boosted, release);
        if (soundPath.empty()) {
            static bool warned = false;
            if (!warned) {
                warned = true;
                log::warn("afterflow: click sound file not found");
            }
            return;
        }
        if (!boosted) {
            audioEngine->playEffect(soundPath, 1.f, 0.f, volume);
            return;
        }
        float const extra = std::clamp(volume - 1.f, 0.f, 1.f);
        audioEngine->playEffect(soundPath, 1.f, 0.f, 1.f + extra);
        audioEngine->playEffect(soundPath, 1.f, 0.f, extra);
    }
    catch (...) {
    }
}

void playChosenSound(float volume, bool release) {
    int const choice = clickSoundChoice();
    bool const touchSet = choice > SOUND_VARIANTS;
    playSoundVariant(touchSet, touchSet ? choice - SOUND_VARIANTS : choice, volume, release);
}

void playClickSound(bool ignoreSwitch) {
    try {
        if (!ignoreSwitch && !clickSoundOn()) {
            return;
        }
        static auto lastPlay = std::chrono::steady_clock::time_point();
        auto const now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double, std::milli>(now - lastPlay).count() < 15.0) {
            return;
        }
        lastPlay = now;
        playChosenSound(clickSoundVolume());
    }
    catch (...) {
    }
}

bool g_soundHeld = false;

void playReleaseSound() {
    try {
        if (!g_soundHeld) {
            return;
        }
        g_soundHeld = false;
        if (!clickSoundOn() || !clickReleaseOn()) {
            return;
        }
        static auto lastPlay = std::chrono::steady_clock::time_point();
        auto const now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double, std::milli>(now - lastPlay).count() < 15.0) {
            return;
        }
        lastPlay = now;
        playChosenSound(clickSoundVolume(), true);
    }
    catch (...) {
    }
}

void playUiSound(char const* file) {
    try {
        auto* mod = Mod::get();
        if (!mod->getSettingValue<bool>("ui-sounds")) {
            return;
        }
        static auto lastPlay = std::chrono::steady_clock::time_point();
        auto const now = std::chrono::steady_clock::now();
        if (std::chrono::duration<double, std::milli>(now - lastPlay).count() < 40.0) {
            return;
        }
        lastPlay = now;
        float const volume = std::clamp(static_cast<float>(mod->getSettingValue<double>("ui-sounds-volume")), 0.f, 1.f);
        auto* audioEngine = FMODAudioEngine::sharedEngine();
        if (!audioEngine || volume <= 0.f) {
            return;
        }
        std::string const path = resolveSoundFile(file);
        if (!path.empty()) {
            audioEngine->playEffect(path, 1.f, 0.f, volume);
        }
    }
    catch (...) {
    }
}

}
