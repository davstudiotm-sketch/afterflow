#include "simple.hpp"

#include <Geode/modify/CCParticleSystemQuad.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

class $modify(SimpleParticleSystem, CCParticleSystemQuad) {
    void draw() {
        if (!afterflow::simple::masterOn() || !afterflow::simple::inLevel()) {
            CCParticleSystemQuad::draw();
            return;
        }
        using afterflow::simple::Opt;
        bool const anyHide = afterflow::simple::active(Opt::PlayerParticles)
            || afterflow::simple::active(Opt::EffectParticles)
            || afterflow::simple::active(Opt::LevelParticles);
        if (anyHide) {
            auto const kind = afterflow::simple::classify(this);
            if (afterflow::simple::hidesParticle(kind)) {
                if (kind != afterflow::simple::ParticleKind::Player && this->isActive()) {
                    this->stopSystem();
                }
                return;
            }
        }
        if (afterflow::simple::active(afterflow::simple::Opt::Culling)) {
            auto const variance = this->getPosVar();
            float const extra = std::max(std::abs(variance.x), std::abs(variance.y));
            if (afterflow::simple::offscreen(this, extra)) {
                return;
            }
        }
        CCParticleSystemQuad::draw();
    }
};
