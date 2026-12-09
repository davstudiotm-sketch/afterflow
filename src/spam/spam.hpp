#pragma once

#include <algorithm>
#include <array>
#include <cmath>

namespace dvspam {

constexpr double TICKS_PER_SECOND = 240.0;

struct Meter {
    static constexpr int CAP = 8;
    std::array<double, CAP> stamps{};
    int count = 0;
    double lastPress = -1e9;
    double lastRelease = -1e9;

    void press(double t) {
        if (count == CAP) {
            std::copy(stamps.begin() + 1, stamps.end(), stamps.begin());
            stamps[CAP - 1] = t;
        }
        else {
            stamps[count++] = t;
        }
        lastPress = t;
    }

    void release(double t) { lastRelease = t; }

    void reset() {
        count = 0;
        lastPress = lastRelease = -1e9;
    }

    double medianGap(int presses) const {
        int const n = std::min(presses, count);
        if (n < 2) return 0.0;
        std::array<double, CAP> gaps{};
        int g = 0;
        for (int i = count - n + 1; i < count; ++i) gaps[g++] = stamps[i] - stamps[i - 1];
        std::sort(gaps.begin(), gaps.begin() + g);
        return (g & 1) ? gaps[g / 2] : 0.5 * (gaps[g / 2 - 1] + gaps[g / 2]);
    }

    double rate(int presses = 4) const {
        double gap = medianGap(presses);
        return gap > 1e-4 ? 1.0 / gap : 0.0;
    }

    bool spamming(double trigger, int presses) const {
        return count >= presses && rate(presses) >= trigger;
    }

    bool alive(double now, double trigger) const {
        if (count == 0) return false;
        double const limit = 1.6 / std::max(trigger, 1.0);
        double r = rate(5);
        double const gap = r > 0.0 ? std::clamp(1.6 / r, std::min(0.05, limit), limit) : limit;
        return now - std::max(lastPress, lastRelease) <= gap;
    }
};

struct Pulse {
    double phase = 0.0;
    double next = 0.0;
    double dither = 0.0;
    unsigned releaseAt = 0;
    bool held = false;

    void start(unsigned tick) {
        next = static_cast<double>(tick);
        dither = 0.0;
        held = false;
        releaseAt = 0;
    }

    void syncHeld(bool down, unsigned tick) {
        if (held != down) {
            held = down;
            releaseAt = tick;
        }
    }

    int step(unsigned tick, double cps, double holdFraction) {
        double const period = TICKS_PER_SECOND / std::clamp(cps, 1.0, 120.0);
        if (held && tick >= releaseAt) {
            held = false;
            return -1;
        }
        if (!held && static_cast<double>(tick) >= next) {
            int const span = std::max(2, static_cast<int>(period));
            double const want = period * holdFraction + dither;
            int const hold = std::clamp(static_cast<int>(std::lround(want)), 1, span - 1);
            dither = std::clamp(want - hold, -1.0, 1.0);
            held = true;
            releaseAt = tick + static_cast<unsigned>(hold);
            next += period;
            if (next <= static_cast<double>(tick)) next = static_cast<double>(tick) + period;
            return 1;
        }
        return 0;
    }
};

struct Hover {
    double target = 0.0;
    double lastY = 0.0;
    bool held = false;
    int dwell = 1 << 20;

    void start(double y) {
        target = lastY = y;
        held = false;
        dwell = 1 << 20;
    }

    double velocity(double y) {
        double vy = y - lastY;
        lastY = y;
        if (std::abs(vy) > 40.0) {
            target = y;
            vy = 0.0;
        }
        ++dwell;
        return vy;
    }

    int flip(bool want) {
        held = want;
        dwell = 0;
        return want ? 1 : -1;
    }

    int hold(double y, double up, double lookahead, int minDwell, double band = 0.35) {
        double const vy = velocity(y);
        double const error = (target - (y + vy * lookahead)) * up;
        bool want = held;
        if (error > band) want = true;
        else if (error < -band) want = false;
        return want != held && dwell >= minDwell ? flip(want) : 0;
    }

    int tap(double y, double up, double lookahead, int minGap) {
        double const vy = velocity(y);
        if (held) return flip(false);
        double const error = (target - (y + vy * lookahead)) * up;
        return error > 0.0 && dwell >= minGap ? flip(true) : 0;
    }

    int swing(double y, bool movingUp, double lead, int minGap) {
        velocity(y);
        if (held) return flip(false);
        bool const away = (movingUp && y + lead > target) || (!movingUp && y - lead < target);
        return away && dwell >= minGap ? flip(true) : 0;
    }
};

struct Slope {
    double k = 1.0;
    double lastX = 0.0, lastY = 0.0;

    void start(double x, double y) {
        lastX = x;
        lastY = y;
    }

    void observe(double x, double y) {
        double const dx = x - lastX, dy = std::abs(y - lastY);
        lastX = x;
        lastY = y;
        if (dx > 0.01 && dx < 50.0 && dy > 0.3 * dx && dy < 4.0 * dx) k += (dy / dx - k) * 0.1;
        k = std::clamp(k, 0.5, 4.0);
    }

    double hold(double slope, double up) const {
        return std::clamp(0.5 + 0.5 * slope * up / k, 0.12, 0.88);
    }
};

}
