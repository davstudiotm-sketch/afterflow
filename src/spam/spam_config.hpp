#pragma once

namespace afterflow {

enum SpamMode { SM_CUBE, SM_SHIP, SM_BALL, SM_UFO, SM_WAVE, SM_ROBOT, SM_SPIDER, SM_SWING, SM_COUNT };
inline constexpr char const* SPAM_MODE_KEYS[SM_COUNT] = { "cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing" };
inline constexpr int SPAM_CPS_DEFAULT[SM_COUNT] = { 30, 20, 30, 24, 15, 30, 30, 30 };
inline constexpr int SPAM_CPS_MIN = 2;
inline constexpr int SPAM_CPS_MAX = 60;
inline constexpr int SPAM_TRIGGER_MIN = 3;
inline constexpr int SPAM_TRIGGER_MAX = 50;

struct SpamConfig {
    bool enabled = true;
    bool quick = false;
    bool straight = true;
    bool match = false;
    bool ufoStraight = false;
    double trigger = 8.0;
    double hold = 0.5;
    int path = 0;
    double angle = 20.0;
    bool on[SM_COUNT] = {};
    double cps[SM_COUNT] = {};
};

}
