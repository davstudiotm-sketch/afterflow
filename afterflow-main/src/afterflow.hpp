#pragma once

#include <Geode/Geode.hpp>
#include <chrono>
#include <string>

namespace afterflow {

constexpr float SOUND_VOLUME_MAX = 2.f;
constexpr int SOUND_VARIANTS = 20;

constexpr double POTATO_BUDGET_MS = 2.5;
constexpr double POTATO_CEILING_MS = 4.0;
constexpr double GUARD_MIN_BUDGET_MS = 1.5;

struct FrameGuard {
    double lateness = 1.0;
    double scale = 1.0;
    std::chrono::steady_clock::time_point lastSample = std::chrono::steady_clock::now();
};

extern FrameGuard frameGuard;
bool safeModeOn();
void setSafeMode(bool enabled);
char const* safeModeText();
bool perfProtectionOn();
void sampleFrameGuard();

extern std::chrono::steady_clock::time_point g_silentUntil;
extern bool g_soundHeld;

bool clickSoundOn();
char const* clickSoundText();
int clickSoundChoice();
float clickSoundVolume();
bool clickReleaseOn();
std::string clickSoundBaseName(bool touchSet, int variant, bool hot, bool release);
std::string resolveSoundFile(std::string const& name);
std::string clickSoundPath(bool touchSet, int variant, bool hot, bool release);
void playSoundVariant(bool touchSet, int variant, float volume, bool release = false);
void playChosenSound(float volume, bool release = false);
void playClickSound(bool ignoreSwitch = false);
void playReleaseSound();
void playUiSound(char const* file);

}
