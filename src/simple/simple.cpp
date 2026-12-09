#include "simple.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>

using namespace geode::prelude;

namespace afterflow::simple {

namespace {

constexpr char const* KEY_MASTER = "simple-mode";
constexpr char const* KEYS[OPT_COUNT] = {
    "simple-particles-player",
    "simple-particles-effects",
    "simple-particles-level",
    "simple-trail-icon",
    "simple-trail-fade",
    "simple-wave",
    "simple-rings",
    "simple-impacts",
    "simple-spawn",
    "simple-culling",
};
constexpr uint32_t RELOAD_MASK = 0x7F;
constexpr float CULL_MARGIN = 260.f;
constexpr float PLAYER_REACH = 110.f;

struct HiddenState {
    bool trail = false;
    bool wave = false;
};

struct Cache {
    bool loaded = false;
    bool master = false;
    bool options[OPT_COUNT] = {};
    uint32_t counter = 0;
    HiddenState hidden[2];
};

Cache g;

bool readBool(char const* key, bool fallback) {
    auto* mod = Mod::get();
    if (!mod || !mod->hasSetting(key)) {
        return fallback;
    }
    return mod->getSettingValue<bool>(key);
}

void writeBool(char const* key, bool value) {
    auto* mod = Mod::get();
    if (mod && mod->hasSetting(key)) {
        mod->setSettingValue<bool>(key, value);
    }
}

void hideNode(CCNode* node, bool& flag) {
    if (!node) {
        return;
    }
    if (node->isVisible()) {
        node->setVisible(false);
    }
    flag = true;
}

void restoreNode(CCNode* node, bool& flag) {
    if (!flag) {
        return;
    }
    flag = false;
    if (node && !node->isVisible()) {
        node->setVisible(true);
    }
}

}

char const* optKey(Opt option) {
    int const index = static_cast<int>(option);
    return (index >= 0 && index < OPT_COUNT) ? KEYS[index] : "";
}

char const* optKeyAt(int index) {
    return (index >= 0 && index < OPT_COUNT) ? KEYS[index] : "";
}

void reload() {
    g.master = readBool(KEY_MASTER, false);
    for (int index = 0; index < OPT_COUNT; ++index) {
        g.options[index] = readBool(KEYS[index], index != static_cast<int>(Opt::WaveTrail));
    }
    g.loaded = true;
}

bool masterOn() {
    if (!g.loaded || (++g.counter & RELOAD_MASK) == 0) {
        reload();
    }
    return g.master;
}

void setMaster(bool enabled) {
    writeBool(KEY_MASTER, enabled);
    reload();
}

bool optionOn(int index) {
    if (index < 0 || index >= OPT_COUNT) {
        return false;
    }
    if (!g.loaded) {
        reload();
    }
    return g.options[index];
}

void setOption(int index, bool enabled) {
    if (index < 0 || index >= OPT_COUNT) {
        return;
    }
    writeBool(KEYS[index], enabled);
    reload();
}

int optionsOnCount() {
    if (!g.loaded) {
        reload();
    }
    int total = 0;
    for (int index = 0; index < OPT_COUNT; ++index) {
        if (g.options[index]) {
            ++total;
        }
    }
    return total;
}

void setAllButWave() {
    for (int index = 0; index < OPT_COUNT; ++index) {
        writeBool(KEYS[index], index != static_cast<int>(Opt::WaveTrail));
    }
    reload();
}

void setNone() {
    for (int index = 0; index < OPT_COUNT; ++index) {
        writeBool(KEYS[index], false);
    }
    reload();
}

bool active(Opt option) {
    if (!g.loaded || (++g.counter & RELOAD_MASK) == 0) {
        reload();
    }
    int const index = static_cast<int>(option);
    return index >= 0 && index < OPT_COUNT && g.master && g.options[index];
}

bool inLevel() {
    auto* manager = GameManager::get();
    return manager && manager->m_playLayer;
}

void tickPlayer(PlayerObject* player, int slot) {
    if (!player || slot < 0 || slot > 1) {
        return;
    }
    auto& hidden = g.hidden[slot];
    if (active(Opt::IconTrail)) {
        hideNode(player->m_regularTrail, hidden.trail);
    }
    else {
        restoreNode(player->m_regularTrail, hidden.trail);
    }
    if (active(Opt::WaveTrail)) {
        hideNode(player->m_waveTrail, hidden.wave);
    }
    else {
        restoreNode(player->m_waveTrail, hidden.wave);
    }
}

bool offscreen(CCNode* node, float extra) {
    if (!node || !node->getParent()) {
        return false;
    }
    auto* director = CCDirector::sharedDirector();
    if (!director) {
        return false;
    }
    CCSize const win = director->getWinSize();
    if (win.width < 1.f || win.height < 1.f) {
        return false;
    }
    CCPoint const point = node->convertToWorldSpace(CCPointZero);
    if (!std::isfinite(point.x) || !std::isfinite(point.y)) {
        return false;
    }
    float const margin = CULL_MARGIN + std::max(0.f, extra);
    return point.x < -margin || point.x > win.width + margin
        || point.y < -margin || point.y > win.height + margin;
}

ParticleKind classify(CCParticleSystem* system) {
    auto* manager = GameManager::get();
    auto* layer = manager ? manager->m_playLayer : nullptr;
    if (system && layer) {
        CCPoint const at = system->convertToWorldSpace(CCPointZero);
        PlayerObject* const players[2] = { layer->m_player1, layer->m_player2 };
        for (auto* player : players) {
            if (!player || !player->getParent()) {
                continue;
            }
            CCPoint const where = player->getParent()->convertToWorldSpace(player->getPosition());
            float const dx = at.x - where.x;
            float const dy = at.y - where.y;
            if (dx * dx + dy * dy <= PLAYER_REACH * PLAYER_REACH) {
                return ParticleKind::Player;
            }
        }
    }
    if (system && system->getDuration() >= 0.f) {
        return ParticleKind::Effect;
    }
    return ParticleKind::Level;
}

bool hidesParticle(ParticleKind kind) {
    switch (kind) {
        case ParticleKind::Player: return active(Opt::PlayerParticles);
        case ParticleKind::Effect: return active(Opt::EffectParticles);
        default: return active(Opt::LevelParticles);
    }
}

}
