#pragma once

#include <Geode/Geode.hpp>
#include <string>

namespace afterflow::fps {

inline constexpr int OVERLAY_TAG = 1095912535;
inline constexpr int RESOLUTION_MIN = 20;
inline constexpr int RESOLUTION_MAX = 100;
inline constexpr int RESOLUTION_STEP = 5;

enum class Filter {
    Blurry,
    Pixelated,
    Mixed,
};

int resolution();
void setResolution(int percent);
Filter filter();
void setFilter(Filter value);
char const* filterName(Filter value);
bool msaaSupported();
bool msaa();
void setMsaa(bool enabled);

void suspend(bool enabled);
void setLogSink(void (*sink)(std::string const&));

bool begin(cocos2d::CCNode* scene);
void finish(cocos2d::CCNode* scene);

}
