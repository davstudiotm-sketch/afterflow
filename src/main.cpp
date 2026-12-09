#include <Geode/Geode.hpp>
#include "spam/spam.hpp"
#include "core/afterflow.hpp"
#include "core/delay_search.hpp"
#include "customization/themes.hpp"
#include "spam/spam_config.hpp"
#include "fps/fps.hpp"
#include "simple/simple.hpp"
#include <Geode/utils/general.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/cocos.hpp>
#include <Geode/utils/VersionInfo.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/ui/SceneEvent.hpp>
#include <Geode/cocos/touch_dispatcher/CCTouchDispatcher.h>
#include <Geode/cocos/misc_nodes/CCRenderTexture.h>
#include <Geode/cocos/platform/CCGL.h>
#include <Geode/cocos/shaders/CCGLProgram.h>
#include <Geode/cocos/kazmath/include/kazmath/kazmath.h>
#include <Geode/modify/MenuLayer.hpp>
#include <Geode/modify/EffectGameObject.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/GameObject.hpp>
#include <Geode/modify/HardStreak.hpp>
#include <Geode/modify/LevelEditorLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>
#include <Geode/modify/RingObject.hpp>
#include <Geode/cocos/layers_scenes_transitions_nodes/CCTransition.h>
#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cwctype>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

#ifdef GEODE_IS_MACOS
#include <signal.h>
#include <sys/types.h>
#include <unistd.h>
#endif

using namespace geode::prelude;
using namespace afterflow;

namespace {

    constexpr int MOD_HOOK_PRIORITY = -1000000;
    constexpr float TICK_DURATION = 0.25f;
    constexpr char const* KEYBIND_STAGE = "keybind-stage";
    constexpr char const* KEYBIND_TERMINAL = "keybind-terminal";
    constexpr char const* KEYBIND_INTRO_DONE = "keybind-intro-done";
    constexpr char const* KEYBIND_CLICK_P1 = "keybind-click-p1";
    constexpr char const* KEYBIND_CLICK_P2 = "keybind-click-p2";
    constexpr char const* KEYBIND_STAGE_PREV = "keybind-stage-prev";
    constexpr char const* KEYBIND_CLICK_SOUND = "keybind-click-sound";
    constexpr char const* KEYBIND_PERF_PROTECTION = "keybind-perf-protection";
    constexpr char const* KEYBIND_SPAM = "keybind-spam-toggle";
    void spamToggle();

    constexpr size_t RECENT_LOG_CAPACITY = 64;
    std::mutex g_recentLogMutex;
    std::deque<std::string> g_recentLog;

    struct LogWorker {
        std::mutex mutex;
        std::condition_variable wake;
        std::vector<std::string> pending;
        std::filesystem::path path;
        bool started = false;
    };

    LogWorker& logWorker() {
        static LogWorker* worker = new LogWorker();
        return *worker;
    }

#ifdef _WIN32
    HANDLE g_terminalLogHandle = INVALID_HANDLE_VALUE;
    std::mutex g_terminalLogIoMutex;
    std::string g_windowsTerminalLogFileName = "afterflow-terminal.log";
#endif

    constexpr uint64_t typeBit(GameObjectType objectType) {
        return 1ull << static_cast<int>(objectType);
    }

    constexpr uint64_t COLLIDING_OBJECT_TYPES = typeBit(GameObjectType::Solid) | typeBit(GameObjectType::Hazard) | typeBit(GameObjectType::Slope) |
                                         typeBit(GameObjectType::CollisionObject) | typeBit(GameObjectType::AnimatedHazard);

    constexpr uint64_t HAZARD_OBJECT_TYPES = typeBit(GameObjectType::Hazard) | typeBit(GameObjectType::AnimatedHazard);

    constexpr uint64_t INTERACTABLE_OBJECT_TYPES =
        typeBit(GameObjectType::YellowJumpPad) | typeBit(GameObjectType::PinkJumpPad) | typeBit(GameObjectType::RedJumpPad) |
        typeBit(GameObjectType::GravityPad) | typeBit(GameObjectType::SpiderPad) | typeBit(GameObjectType::YellowJumpRing) |
        typeBit(GameObjectType::PinkJumpRing) | typeBit(GameObjectType::RedJumpRing) | typeBit(GameObjectType::GravityRing) |
        typeBit(GameObjectType::GreenRing) | typeBit(GameObjectType::DropRing) | typeBit(GameObjectType::CustomRing) |
        typeBit(GameObjectType::DashRing) | typeBit(GameObjectType::GravityDashRing) | typeBit(GameObjectType::SpiderOrb) |
        typeBit(GameObjectType::InverseGravityPortal) | typeBit(GameObjectType::NormalGravityPortal) |
        typeBit(GameObjectType::GravityTogglePortal);

    constexpr uint64_t MODE_PORTAL_OBJECT_TYPES =
        typeBit(GameObjectType::ShipPortal) | typeBit(GameObjectType::CubePortal) | typeBit(GameObjectType::BallPortal) |
        typeBit(GameObjectType::UfoPortal) | typeBit(GameObjectType::WavePortal) | typeBit(GameObjectType::RobotPortal) |
        typeBit(GameObjectType::SpiderPortal) | typeBit(GameObjectType::SwingPortal) | typeBit(GameObjectType::DualPortal) |
        typeBit(GameObjectType::SoloPortal) | typeBit(GameObjectType::TeleportPortal) | typeBit(GameObjectType::TeleportOrb);

    constexpr uint64_t SIZE_PORTAL_OBJECT_TYPES = typeBit(GameObjectType::RegularSizePortal) | typeBit(GameObjectType::MiniSizePortal);

    constexpr int HOLD_SAMPLE_COUNT = 8;
    constexpr int SPIDER_LAND_TICKS = 12;
    constexpr int SPAM_STREAK_COUNT = 3;
    constexpr int WAVE_TURN_MARGIN_TICKS[] = { 4, 8, 12 };
    constexpr int WAVE_MIN_TURN_TICKS = 6;
    constexpr int WAVE_ESCAPE_TICKS = 16;
    constexpr int ROBOT_HOLD_TICKS[] = { 6, 14, 26, 45 };
    constexpr int SPIDER_RETAP_TICKS[] = { 4, 8, 12 };
    constexpr int SPIDER_MIN_RETAP_TICKS = 4;
    constexpr int SHIP_RECOVERY_TICKS[] = { 8, 16, 24 };
    constexpr int UFO_REFLAP_TICKS[] = { 6, 12, 18 };

    bool hasType(uint64_t typeMask, GameObject* gameObject) {
        auto objectType = static_cast<unsigned>(gameObject->m_objectType);
        return objectType < 64 && ((typeMask >> objectType) & 1);
    }

#ifdef AFTERFLOW_LEGACY_GEODE
    using GameIntList = gd::vector<int>;
    using GameObjectList = gd::vector<GameObject*>;
#else
    using GameIntList = std::vector<int>;
    using GameObjectList = std::vector<GameObject*>;
#endif

    template <class T>
    T* childByType(CCNode* node) {
        if (!node) {
            return nullptr;
        }
        auto* children = node->getChildren();
        if (!children) {
            return nullptr;
        }
        for (unsigned int index = 0; index < children->count(); ++index) {
            auto* child = static_cast<CCNode*>(children->objectAtIndex(index));
            if (!child) {
                continue;
            }
            if (auto* typed = typeinfo_cast<T*>(child)) {
                return typed;
            }
        }
        return nullptr;
    }

    float speedPortalValue(int objectId) {
        switch (objectId) {
            case 200: return 0.7f;
            case 201: return 0.9f;
            case 202: return 1.1f;
            case 203: return 1.3f;
            case 1334: return 1.6f;
            default: return 0.f;
        }
    }

    struct Stage {
        bool isEnabled;
        int ticksAllModes;
        int ticksWaveMode;
        bool isCustom;
    };

    constexpr Stage STAGE_TABLE[] = {
        { true, 2, 2, false },
        { true, 4, 4, false },
        { true, 8, 8, false },
        { true, 16, 8, false },
        { true, 24, 12, false },
        { true, 32, 16, false },
        { true, 40, 20, false },
        { true, 80, 40, false },
        { false, 0, 0, false },
    };
    constexpr int STAGE_TABLE_SIZE = sizeof(STAGE_TABLE) / sizeof(STAGE_TABLE[0]);

    constexpr int STAGE_MAX_STAGES = 24;
    constexpr int CUSTOM_STAGE_LIMIT = 4;
    constexpr int CUSTOM_TICKS_MIN = 1;
    constexpr int CUSTOM_TICKS_MAX = MAX_DELAY_TICKS;
    constexpr int CUSTOM_TICKS_SAFE = 120;
    constexpr int FLYER_SEARCH_SAFE_TICKS = 40;
    constexpr int SEARCH_SCALE_START_TICKS = 60;
    constexpr int ORB_BUFFER_MAX = 380;
    int g_searchWindowTicks = 0;
    constexpr int ORB_BUFFER_DEFAULT = 16;
    constexpr int MODE_TICK_COUNT = 8;
    char const* const MODE_TICK_NAMES[MODE_TICK_COUNT] = {
        "cube", "ship", "ball", "ufo", "wave", "robot", "spider", "swing"
    };

    struct CustomStage {
        int ticksAll;
        int ticksWave;
    };

    std::vector<CustomStage> g_customStages;
    bool g_customStagesLoaded = false;

    int clampCustomTicks(int value) {
        return std::clamp(value, CUSTOM_TICKS_MIN, CUSTOM_TICKS_MAX);
    }

    int g_advantageTicks = 0;

    void rearmAssist();
    bool ensureGhosts(PlayLayer* gameLayer);

    constexpr double LADDER_REFERENCE_WORK = 1408.0;

    struct SearchAdvantage {
        double budgetScale;
        double frameCap;
        double floorCapMs;
    };

    double ladderWork(int ticks) {
        double sims = static_cast<double>(ticks);
        return sims * static_cast<double>(ticks + 12);
    }

    std::vector<SearchAdvantage> const& advantageTable() {
        static std::vector<SearchAdvantage> const table = [] {
            std::vector<SearchAdvantage> built;
            built.reserve(CUSTOM_TICKS_MAX + 1);
            for (int ticks = 0; ticks <= CUSTOM_TICKS_MAX; ++ticks) {
                double const t = static_cast<double>(ticks) / static_cast<double>(CUSTOM_TICKS_MAX);
                SearchAdvantage entry;
                double const curve = 1.0 + 11.0 * std::pow(t, 1.8);
                double const needed = 1.1 * ladderWork(ticks) / LADDER_REFERENCE_WORK;
                entry.budgetScale = std::clamp(std::max(curve, needed), 1.0, 150.0);
                if (!built.empty()) {
                    entry.budgetScale = std::max(entry.budgetScale, built.back().budgetScale);
                }
                entry.frameCap = 0.85 + 6.5 * std::pow(t, 1.4);
                entry.floorCapMs = 6.0 + 494.0 * std::pow(t, 1.4);
                built.push_back(entry);
            }
            return built;
        }();
        return table;
    }

    SearchAdvantage const& advantageAt(int ticks) {
        return advantageTable()[static_cast<size_t>(std::clamp(ticks, 0, CUSTOM_TICKS_MAX))];
    }

    void showHighTicksPopup() {
        bool const es = Mod::get()->getSettingValue<std::string>("ui-language") == "es";
        std::string message = es ? fmt::format(
            "retrasos de mas de {0} ticks pueden dar lag o funcionar peor que {0}.\n"
            "tu juego puede trabarse o la etapa puede portarse raro.",
            CUSTOM_TICKS_SAFE
        ) : fmt::format(
            "delays over {0} ticks may lag or work worse than {0}.\n"
            "your game might stutter or the stage might act weird.",
            CUSTOM_TICKS_SAFE
        );
        FLAlertLayer::create(es ? "advertencia" : "warning", message.c_str(), es ? "entendido" : "ok i understand")->show();
    }

    constexpr char const* ORB_WARNING_HIDDEN = "orb-buffer-warning-hidden";

    void showOrbBufferWarning(bool spanish) {
        std::string body = spanish
            ? "el orb buffer tiene bugs y no funciona en algunos casos.\n"
              "puede fallar con ciertos orbs, el click puede llegar tarde y las ventanas muy largas pueden dar lag.\n"
              "usalo bajo tu propio riesgo."
            : "orb buffer has bugs and does not work in some cases.\n"
              "it can miss some orbs, the click can come late and very long windows can lag.\n"
              "use it at your own risk.";
        auto* alert = createQuickPopup(
            spanish ? "advertencia" : "warning",
            body,
            "ok",
            spanish ? "no mostrar mas" : "don't show again",
            [](FLAlertLayer*, bool hideForever) {
                if (hideForever) {
                    Mod::get()->setSavedValue<bool>(ORB_WARNING_HIDDEN, true);
                    (void)Mod::get()->saveData();
                }
            }
        );
        if (!alert || !alert->m_mainLayer || !alert->m_buttonMenu) {
            return;
        }
        auto* background = childByType<CCScale9Sprite>(alert->m_mainLayer);
        if (!background) {
            return;
        }
        auto* caption = ButtonSprite::create(spanish ? "EN" : "ES", 36, true, "bigFont.fnt", "GJ_button_01.png", 26.f, 0.6f);
        Ref<FLAlertLayer> alertRef = alert;
        auto* toggle = CCMenuItemExt::createSpriteExtra(caption, [alertRef, spanish](CCMenuItemSpriteExtra*) {
            Loader::get()->queueInMainThread([alertRef, spanish] {
                alertRef->removeFromParentAndCleanup(true);
                showOrbBufferWarning(!spanish);
            });
        });
        auto const worldPoint = background->convertToWorldSpace(ccp(30.f, background->getContentSize().height - 24.f));
        toggle->setPosition(alert->m_buttonMenu->convertToNodeSpace(worldPoint));
        alert->m_buttonMenu->addChild(toggle);
    }

    void loadCustomStages() {
        if (g_customStagesLoaded) {
            return;
        }
        g_customStagesLoaded = true;
        g_customStages.clear();
        std::string raw = Mod::get()->getSavedValue<std::string>("custom-stages", "");
        size_t start = 0;
        while (start <= raw.size()) {
            size_t end = raw.find(';', start);
            if (end == std::string::npos) {
                end = raw.size();
            }
            std::string piece = raw.substr(start, end - start);
            if (!piece.empty() && static_cast<int>(g_customStages.size()) < CUSTOM_STAGE_LIMIT) {
                int ticksAll = 0;
                int ticksWave = 0;
                if (std::sscanf(piece.c_str(), "%d:%d", &ticksAll, &ticksWave) == 2) {
                    g_customStages.push_back({ clampCustomTicks(ticksAll), clampCustomTicks(ticksWave) });
                }
                else {
                    g_customStages.push_back({ 8, 8 });
                }
            }
            start = end + 1;
        }
    }

    void saveCustomStages() {
        std::string raw;
        for (size_t index = 0; index < g_customStages.size(); ++index) {
            if (index > 0) { raw += ';'; }
            raw += fmt::format("{}:{}", g_customStages[index].ticksAll, g_customStages[index].ticksWave);
        }
        Mod::get()->setSavedValue<std::string>("custom-stages", raw);
        (void)Mod::get()->saveData();
    }

    CustomStage* customStageFor(int stageIndex) {
        loadCustomStages();
        int custom = stageIndex - STAGE_TABLE_SIZE;
        if (custom >= 0 && custom < static_cast<int>(g_customStages.size())) {
            return &g_customStages[custom];
        }
        return nullptr;
    }

    int stageTotalCount() {
        loadCustomStages();
        return STAGE_TABLE_SIZE + static_cast<int>(g_customStages.size());
    }

    bool stageEnabledAt(int index) {
        if (index >= 0 && index < STAGE_TABLE_SIZE) {
            return STAGE_TABLE[index].isEnabled;
        }
        loadCustomStages();
        return index >= STAGE_TABLE_SIZE && index < stageTotalCount();
    }

    int g_modeTicks[MODE_TICK_COUNT] = {};
    bool g_modeTicksLoaded = false;

    int clampModeTicks(int value) {
        return std::clamp(value, 0, CUSTOM_TICKS_MAX);
    }

    void loadModeTicks() {
        if (g_modeTicksLoaded) {
            return;
        }
        g_modeTicksLoaded = true;
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            g_modeTicks[index] = 0;
        }
        std::string raw = Mod::get()->getSavedValue<std::string>("mode-ticks", "");
        size_t start = 0;
        int slot = 0;
        while (start <= raw.size() && slot < MODE_TICK_COUNT) {
            size_t end = raw.find(',', start);
            if (end == std::string::npos) {
                end = raw.size();
            }
            if (end > start) {
                int value = 0;
                bool found = false;
                for (size_t index = start; index < end; ++index) {
                    char character = raw[index];
                    if (character >= '0' && character <= '9') {
                        value = value * 10 + (character - '0');
                        found = true;
                    }
                }
                if (found) {
                    g_modeTicks[slot] = clampModeTicks(value);
                }
                ++slot;
            }
            start = end + 1;
        }
    }

    void saveModeTicks() {
        std::string raw;
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            if (index > 0) {
                raw += ',';
            }
            raw += std::to_string(g_modeTicks[index]);
        }
        Mod::get()->setSavedValue<std::string>("mode-ticks", raw);
        (void)Mod::get()->saveData();
    }

    int modeTicksAt(int mode) {
        loadModeTicks();
        if (mode < 0 || mode >= MODE_TICK_COUNT) {
            return 0;
        }
        return g_modeTicks[mode];
    }

    void setModeTicksAt(int mode, int value) {
        loadModeTicks();
        if (mode < 0 || mode >= MODE_TICK_COUNT) {
            return;
        }
        g_modeTicks[mode] = clampModeTicks(value);
        saveModeTicks();
        rearmAssist();
    }

    int clearModeTicks() {
        loadModeTicks();
        int cleared = 0;
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            if (g_modeTicks[index] > 0) {
                ++cleared;
            }
            g_modeTicks[index] = 0;
        }
        saveModeTicks();
        return cleared;
    }

    struct QueuedInput {
        int ticksRemaining;
        bool isDown;
    };

    struct ObjSnapshot {
        GameObject* gameObject;
        bool isObjectActivated;
        EffectGameObject* effectObject;
        bool isActivatedByEffect;
        bool byPlayer1;
        bool byPlayer2;
        bool animationTriggered = false;
    };

    struct ProbeOrb {
        RingObject* ringObject = nullptr;
        PlayerObject* playerObject = nullptr;
        float touchDistanceSquared = 0.f;
        float closeDistanceSquared = 0.f;
        int touchSampleTick = -1;
        int closeSampleTick = -1;
    };

    struct HoldStats {
        int holdSamples[HOLD_SAMPLE_COUNT] = {};
        int sampleCount = 0;
        int nextSampleIndex = 0;

        void add(int tickCount) {
            holdSamples[nextSampleIndex] = std::clamp(tickCount, 1, CUSTOM_TICKS_MAX);
            nextSampleIndex = (nextSampleIndex + 1) % HOLD_SAMPLE_COUNT;
            sampleCount = std::min(sampleCount + 1, HOLD_SAMPLE_COUNT);
        }

        int pick(int fallbackValue, int percentile) const {
            if (sampleCount == 0) {
                return fallbackValue;
            }
            int scratchSamples[HOLD_SAMPLE_COUNT];
            std::copy(holdSamples, holdSamples + sampleCount, scratchSamples);
            int sampleIndex = std::min(sampleCount - 1, sampleCount * percentile / 100);
            std::nth_element(scratchSamples, scratchSamples + sampleIndex, scratchSamples + sampleCount);
            return scratchSamples[sampleIndex];
        }
    };

    enum class InputKind { Tap, Wave, Robot, Other };

    struct Buffer {

        PlayerObject* ghostPlayer1 = nullptr;
        PlayerObject* ghostPlayer2 = nullptr;
        CCLayer* ghostRenderLayer = nullptr;
        PlayLayer* ghostOwner = nullptr;
        unsigned ghostLayerBaseIndex = 0;
        bool performanceMode = false;
        double userBudgetMilliseconds = 6.0;
        bool automaticBudget = true;
        int keyStates[6] = { 0, 0, 0, 0, 0, 0 };
        std::unordered_set<GameObject*> simulationDisabledObjects;

        bool isSimulating = false;
        bool isInjecting = false;
        bool hasGhostDied = false;
        bool hasGhostHitPortal = false;
        bool hasRealInput = false;
        bool hasAppliedInput = false;
        bool isFirstPlayer = true;

        bool isEnabled = true;
        int stageIndex = 0;
        int ticksAllModes = 2;
        int ticksWaveMode = 2;

        std::deque<QueuedInput> queuedInputs;
        int inputShiftTicks = 0;

        float tickLengthSeconds = TICK_DURATION;
        int ticksSinceInput = 999;
        int rapidInputTicks = 0;

        bool smartEnabled = true;
        bool consoleEnabled = false;
        double budgetMilliseconds = 6.0;
        bool practiceModeOnly = true;
        int groundHorizonTicks = 130;
        int releaseShiftTicks = 0;
        int waveHorizonTicks = 65;
        bool assumeOrbHits = true;
        bool isHeld1 = false, isHeld2 = false;
        bool isAuto1 = false, isAuto2 = false;
        bool orbTimingEnabled = true;
        int orbClickDelayTicks = 0;
        int autoReleaseTick1 = -1, autoReleaseTick2 = -1;
        bool wasOrbTiming = false;
        bool tryBothOrbCandidates = true;
        bool orbClickEnabled = true;
        bool hasTouchedOrb = false;
        bool skipPressHandling = false;
        bool avoidMovingObjects = true;
        bool hasSeenMover = false;
        bool trackMovingObjects = false;
        bool autoReleaseEnabled = false;
        int autoReleaseWindowTicks = 6;
        bool wasAutoReleased = false;
        int spamGapTicks = 16;
        bool waveMarginEnabled = true;
        bool waveVersion46Mode = false;
        bool orbAlignEnabled = true;
        bool orbAlignToGround = false;
        bool ignoreTouchingObjects = true;
        bool hasRealRectangle = false;
        CCRect realRectanglePlayer1, realRectanglePlayer2;
        std::unordered_set<GameObject*> harmlessObjects;
        int baseEscapeTicks = -1;
        int baseCrashTicks = -1;

        bool lowLatencyMode = false;
        bool explainEnabled = false;
        bool deathLogEnabled = false;
        bool captureKillerObject = false;
        bool hasBaseTouchedDown = false;
        bool hasSeenKiller = false;
        int killerCollisionTick = -1;
        int killerObjectId = 0, killerObjectType = -1;
        bool killerWithoutTouch = false, isKillerDisabled = false;
        CCRect killerRectangle, ghostDeathRectangle;
        bool robustSaveMode = true;
        float ghostHorizontalShift = 0.f;
        int lateCrashTicks = 90;
        bool predictMovingObjects = false;
        bool shipBufferEnabled = false;
        int shipSpamGapTicks = 6;
        int shipMaxDelayTicks = 2;

        bool performanceLogEnabled = false;
        int simulationRunCount = 0;
        long simulatedTickCount = 0;
        bool clickBetweenFramesSync = true;
        float firstStepScale = 1.f;
        bool isInRealUpdate = false;
        float tickStartPositionX = 0.f;
        float tickDeltaX = 0.f;
        bool dashAutoReleaseEnabled = false;
        bool autoDashEnabled = false;
        std::unordered_set<GameObject*> usedOrbs;
        bool moreTimeEnabled = true;
        bool ballSmartEnabled = true;
        bool swingSmartEnabled = true;
        bool trainingMode = false;
        bool perLevelStats = true;
        bool heatmapEnabled = true;

        CCLabelBMFont* hintTextLabel = nullptr;
        CCDrawNode* heatmapNode = nullptr;
        bool ufoSmartEnabled = true;
        bool spiderSmartEnabled = true;
        int retapTick = -1;
        bool robotSmartEnabled = true;
        bool robotAutoReleaseEnabled = false;
        bool autoNormalRunsEnabled = false;
        CCLabelBMFont* autoTagLabel = nullptr;
        CCLabelBMFont* watermarkLabel = nullptr;
        bool wasUsedThisAttempt = false;
        bool learningEnabled = true;
        bool fullSimulationState = true;

        int orbWindowTicks = 6;
        bool orbBufferEnabled = false;
        int orbBufferTicks = 16;
        bool probeFull = false;
        int simulationTick = 0;
        int firstOrbTouchTick = -1;
        int orbUseTick = -1;
        RingObject* firstOrbRingObject = nullptr;
        PlayerObject* firstOrbPlayerObject = nullptr;
        int orbCloseSampleTick = -1;
        float orbTouchDistanceSquared = 0.f;
        float orbCloseDistanceSquared = 0.f;
        RingObject* intendedOrbObject = nullptr;
        RingObject* pressOrbRingObject = nullptr;
        int inputTickIndex = 0;
        std::vector<ProbeOrb> probeOrbCandidates;
        bool isProbing = false;
        bool driftCheckEnabled = false;
        std::vector<CCPoint>* recordedPath = nullptr;
        bool showPathEnabled = false;
        CCDrawNode* pathDrawNode = nullptr;
        int pathHoldUntilTick = 0;

        std::unordered_set<GameObject*> simulationUsedObjects;
        std::vector<ObjSnapshot> objectSnapshots;
        std::unordered_set<GameObject*> boostedOrbs;
        bool inOrbBoost = false;
        bool orbBoostAllowed = false;
    } state;

    HoldStats tapHoldHistory, robotHoldHistory;
    int currentTick = 0;
    int lastPressTick = -1;
    InputKind lastPressKind = InputKind::Other;
    std::chrono::steady_clock::time_point clickStartTime;
    std::chrono::steady_clock::time_point searchStartTime;
    int debugBestDelay = 0;
    int debugBestResult = -1;
    int robotUsedHoldTicks = -1;
    bool isQuickScore = false;
    bool isMarginUsed = false;
    bool g_inEditor = false;
    bool g_stageKeyCapture = false;
    CCScene* g_currentScene = nullptr;
    bool g_currentSceneIsEditor = false;

    void cycleStage(int direction);
    void setStageIndex(int stageIndex);
    void toggleTerminal();
    void toggleAfterflowPanel();
    std::string stageText();

    float stepScale() {
        float deltaTime = state.tickLengthSeconds;
        if (!(deltaTime > 0.001f && deltaTime < 2.f)) {
            return 1.f;
        }
        return std::clamp(TICK_DURATION / deltaTime, 0.25f, 8.f);
    }

    int st(int ticksAt240Hz) {
        if (ticksAt240Hz <= 0) {
            return ticksAt240Hz;
        }
        return std::max(1, static_cast<int>(std::lround(ticksAt240Hz * stepScale())));
    }

    int activeModeIndex() {
        auto* manager = GameManager::get();
        if (!manager || !manager->m_playLayer) {
            return -1;
        }
        auto* player = manager->m_playLayer->m_player1;
        if (!player) {
            return -1;
        }
        if (player->m_isShip) { return 1; }
        if (player->m_isBall) { return 2; }
        if (player->m_isBird) { return 3; }
        if (player->m_isDart) { return 4; }
        if (player->m_isRobot) { return 5; }
        if (player->m_isSpider) { return 6; }
        if (player->m_isSwing) { return 7; }
        return 0;
    }

    int stageTicksForMode(int mode) {
        if (mode == 4) {
            return state.ticksWaveMode;
        }
        if (mode == 1) {
            return std::clamp(state.shipMaxDelayTicks, 0, 16);
        }
        return state.ticksAllModes;
    }
    std::string wineUser() {
        if (auto* userName = std::getenv("USER"); userName && *userName) {
            return userName;
        }
        if (auto* logName = std::getenv("LOGNAME"); logName && *logName) {
            return logName;
        }
        return "unknown";
    }

    std::filesystem::path wineRuntimeDir() {
        static std::filesystem::path const runtimeDirectory = [] {
            std::string user = wineUser();
            std::error_code errorCode;
            auto sharedMemoryRoot = std::filesystem::path("Z:\\dev\\shm");
            auto sharedMemoryDirectory = sharedMemoryRoot / ("afterflow-" + user);
            if (std::filesystem::is_directory(sharedMemoryRoot, errorCode)) {
                std::filesystem::create_directories(sharedMemoryDirectory, errorCode);
                if (!errorCode) {
                    return sharedMemoryDirectory;
                }
            }
            auto fallbackDirectory = std::filesystem::path("Z:\\tmp") / ("afterflow-" + user);
            std::filesystem::create_directories(fallbackDirectory, errorCode);
            return fallbackDirectory;
        }();
        return runtimeDirectory;
    }

    enum class HostOS {
        Windows,
        Linux,
        Mac,
        Android,
        IOS,
    };

    bool isMobileHost() {
#ifdef GEODE_IS_MOBILE
        return true;
#else
        return false;
#endif
    }

    bool potatoMode() {
        return Mod::get()->getSettingValue<bool>("potato-mode");
    }

    bool getLauncherGlass() {
        if (!isMobileHost() || potatoMode()) {
            return false;
        }
        return Mod::get()->getSettingValue<bool>("mobile-launcher-glass");
    }

    bool longPhoneMode() {
        if (!isMobileHost()) {
            return false;
        }
        return Mod::get()->getSettingValue<bool>("mobile-long-phone-mode");
    }

    CCRect buttonArea(CCRect const& safeArea) {
        if (!longPhoneMode()) {
            return safeArea;
        }
        auto winSize = CCDirector::get()->getWinSize();
        return CCRect(0.f, 0.f, winSize.width, winSize.height);
    }

    bool showFloatingLauncher() {
        if (!isMobileHost()) {
            return false;
        }
        return Mod::get()->getSettingValue<bool>("mobile-floating-button");
    }

    HostOS hostOS() {
#if defined(GEODE_IS_ANDROID)
        return HostOS::Android;
#elif defined(GEODE_IS_IOS)
        return HostOS::IOS;
#elif defined(GEODE_IS_MACOS)
        return HostOS::Mac;
#else
        static HostOS const hostOperatingSystem = geode::utils::platform::isWine() ? HostOS::Linux : HostOS::Windows;
        return hostOperatingSystem;
#endif
    }

    char const* hostOSName() {
        switch (hostOS()) {
            case HostOS::Linux: return "linux";
            case HostOS::Mac: return "macos";
            case HostOS::Android: return "android";
            case HostOS::IOS: return "ios";
            default: return "windows";
        }
    }

    char const* hostOSDescription() {
        switch (hostOS()) {
            case HostOS::Linux: return "proton/wine";
            case HostOS::Mac: return "native";
            case HostOS::Android: return "mobile";
            case HostOS::IOS: return "mobile";
            default: return "native";
        }
    }

    void ensureWineRuntimeDir() {
        if (hostOS() != HostOS::Linux) {
            return;
        }
        auto runtimeDirectory = wineRuntimeDir();
        std::error_code errorCode;
        std::filesystem::create_directories(runtimeDirectory, errorCode);
        std::filesystem::permissions(
            runtimeDirectory,
            std::filesystem::perms::owner_all,
            std::filesystem::perm_options::replace,
            errorCode
        );
    }

    std::filesystem::path tempDirectory() {
        std::error_code errorCode;
        auto directory = std::filesystem::temp_directory_path(errorCode);
        if (errorCode || directory.empty()) {
            return {};
        }
        return directory;
    }

    std::filesystem::path macRuntimeDir() {
        static std::filesystem::path const runtimeDirectory = [] {
            auto directory = tempDirectory();
            auto name = "afterflow-" + wineUser();
            return directory.empty() ? std::filesystem::path(name) : directory / name;
        }();
        return runtimeDirectory;
    }

    void ensureMacRuntimeDir() {
        if (hostOS() != HostOS::Mac) {
            return;
        }
        auto runtimeDirectory = macRuntimeDir();
        std::error_code errorCode;
        std::filesystem::create_directories(runtimeDirectory, errorCode);
        std::filesystem::permissions(
            runtimeDirectory,
            std::filesystem::perms::owner_all,
            std::filesystem::perm_options::replace,
            errorCode
        );
    }

    std::string shellQuote(std::string const& value) {
        std::string result = "'";
        for (char character : value) {
            if (character == '\'') {
                result += "'\\''";
            }
            else {
                result += character;
            }
        }
        result += '\'';
        return result;
    }

    bool isTerminalEnabled() {
        if (isMobileHost()) {
            return false;
        }
        return Mod::get()->getSettingValue<bool>("terminal-enabled");
    }

    ccColor3B getUIPrimaryColor() {
        return Mod::get()->getSettingValue<ccColor3B>("ui-primary-color");
    }

    ccColor3B getUISecondaryColor() {
        return Mod::get()->getSettingValue<ccColor3B>("ui-secondary-color");
    }

    ccColor3B getUISurfaceColor() {
        return Mod::get()->getSettingValue<ccColor3B>("ui-surface-color");
    }

    ccColor3B getUITextColor() {
        return Mod::get()->getSettingValue<ccColor3B>("ui-text-color");
    }

    bool getUIGlow() {
        return !potatoMode() && Mod::get()->getSettingValue<bool>("ui-glow");
    }

    bool getUIGlass() {
        return !potatoMode() && Mod::get()->getSettingValue<bool>("ui-glass");
    }

    constexpr float PANEL_SCALE_MIN = 0.4f;
    constexpr float PANEL_SCALE_MAX = 1.2f;
    constexpr float FONT_SCALE_MIN = 0.8f;
    constexpr float FONT_SCALE_MAX = 2.0f;

    float getUIPanelScale() {
        float const value = static_cast<float>(Mod::get()->getSettingValue<double>("ui-panel-scale"));
        return std::clamp(value, PANEL_SCALE_MIN, PANEL_SCALE_MAX);
    }

    constexpr float FONT_SCALE_BOOST = 1.0f;
    constexpr float MOBILE_FONT_BOOST = 0.93f;

    float getUIFontScale() {
        float boost = FONT_SCALE_BOOST * (isMobileHost() ? MOBILE_FONT_BOOST : 1.f);
        float const value = static_cast<float>(Mod::get()->getSettingValue<double>("ui-font-scale"));
        return std::clamp(value, FONT_SCALE_MIN, FONT_SCALE_MAX) * boost;
    }

    std::filesystem::path macTerminalCommandPath() {
        return macRuntimeDir() / "afterflow-terminal.command";
    }

    std::filesystem::path macTerminalPidPath() {
        return macRuntimeDir() / "terminal.pid";
    }

    std::filesystem::path macTerminalClosePath() {
        return macRuntimeDir() / "close";
    }

    std::filesystem::path terminalEnabledFlagPath() {
        return wineRuntimeDir() / "terminal-enabled";
    }

    void writeTerminalFlags() {
        if (hostOS() != HostOS::Linux) {
            return;
        }
        ensureWineRuntimeDir();
        std::ofstream terminalEnabledFile(terminalEnabledFlagPath(), std::ios::trunc);
        if (terminalEnabledFile) {
            terminalEnabledFile << (isTerminalEnabled() ? "1\n" : "0\n");
        }
    }

    std::filesystem::path terminalLogPath() {
        if (hostOS() == HostOS::Linux) {
            return wineRuntimeDir() / "terminal.log";
        }
        if (hostOS() == HostOS::Mac) {
            return macRuntimeDir() / "terminal.log";
        }
        auto directory = tempDirectory();
#ifdef _WIN32
        auto fileName = g_windowsTerminalLogFileName;
#else
        std::string fileName = "afterflow-terminal.log";
#endif
        return directory.empty() ? std::filesystem::path(fileName) : directory / fileName;
    }

    std::filesystem::path windowsTerminalScriptPath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.vbs") : directory / "afterflow-terminal.vbs";
    }

    std::filesystem::path windowsTerminalLegacyBatchPath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.bat") : directory / "afterflow-terminal.bat";
    }

    std::filesystem::path windowsTerminalPowerShellPath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.ps1") : directory / "afterflow-terminal.ps1";
    }

    std::filesystem::path windowsTerminalPidPath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.pid") : directory / "afterflow-terminal.pid";
    }

    std::filesystem::path windowsTerminalClosePath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.close") : directory / "afterflow-terminal.close";
    }

#ifdef _WIN32
    std::filesystem::path windowsTerminalErrorPath() {
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-terminal.error") : directory / "afterflow-terminal.error";
    }
#endif

    std::filesystem::path terminalScriptPath() {
        if (hostOS() == HostOS::Linux) {
            return wineRuntimeDir() / "terminal.sh";
        }
        if (hostOS() == HostOS::Mac) {
            return macTerminalCommandPath();
        }
        return windowsTerminalScriptPath();
    }

    std::filesystem::path cycleTriggerPath() {
        if (hostOS() == HostOS::Linux) {
            return wineRuntimeDir() / "cycle-stage";
        }
        if (hostOS() == HostOS::Mac) {
            return macRuntimeDir() / "cycle-stage";
        }
        auto directory = tempDirectory();
        return directory.empty() ? std::filesystem::path("afterflow-cycle-stage") : directory / "afterflow-cycle-stage";
    }

    void writeWineTerminalScript() {
        ensureWineRuntimeDir();
        std::ofstream outputFile(terminalScriptPath(), std::ios::trunc | std::ios::binary);
        if (!outputFile) {
            return;
        }
        outputFile << R"SH(#!/usr/bin/env bash
set -u
export PATH="/usr/local/bin:/usr/bin:/bin:${PATH:-}"
RUNDIR="/dev/shm/afterflow-$(id -un)"
if [ ! -d /dev/shm ] || [ ! -w /dev/shm ]; then
    RUNDIR="/tmp/afterflow-$(id -un)"
fi
mkdir -p "$RUNDIR" 2>/dev/null || true
chmod 700 "$RUNDIR" 2>/dev/null || true
LOG="$RUNDIR/terminal.log"
CLOSE="$RUNDIR/close"
PIDFILE="$RUNDIR/kitty.pid"
CYCLE="$RUNDIR/cycle-stage"
CYCLE_HELPER="$RUNDIR/cycle-helper.sh"
KITTY_CONF="$RUNDIR/kitty.conf"
CLASS="afterflow"

if [ "${1:-}" = "--inside" ]; then
    clear
    rm -f "$CLOSE"
    printf '\n\033[1;38;5;141mAfter Dav\033[0m  predictive input buffer\n\n'
    stty -echo -icanon min 1 time 0 2>/dev/null || true
    tail -n 12 -F "$LOG" &
    TAIL_PID=$!
    cleanup() {
        kill "$TAIL_PID" 2>/dev/null || true
        wait "$TAIL_PID" 2>/dev/null || true
        rm -f "$CLOSE"
        stty echo icanon 2>/dev/null || true
    }
    trap 'exit 0' INT TERM HUP
    trap cleanup EXIT
    while true; do
        if [ -e "$CLOSE" ]; then
            rm -f "$CLOSE"
            exit 0
        fi
        if ! IFS= read -rsn1 -t 0.25 ch; then
            continue
        fi
        if [ "$ch" = $'\e' ]; then
            seq="$ch"
            while IFS= read -rsn1 -t 0.15 c; do
                seq+="$c"
                case "$seq" in
                    $'\e[17~'|$'\e[17u'|$'\e[17;'*'~'|$'\e[17;'*'u')
                        printf 'cycle\n' > "$CYCLE"
                        break
                        ;;
                    $'\e[20~'|$'\e[20;'*'~'|$'\e[20u'|$'\e[20;'*'u')
                        exit 0
                        ;;
                esac
                [ "${#seq}" -ge 16 ] && break
            done
        fi
    done
fi

cd "$HOME" 2>/dev/null || cd /tmp

printf '#!/bin/sh\nprintf "cycle\\n" > "%s"\n' "$CYCLE" > "$CYCLE_HELPER" 2>/dev/null || true
chmod 700 "$CYCLE_HELPER" 2>/dev/null || true
: > "$KITTY_CONF" 2>/dev/null || true
KITTY_USER_CONF="${KITTY_CONFIG_DIRECTORY:-$HOME/.config/kitty}/kitty.conf"
if [ -f "$KITTY_USER_CONF" ]; then
    printf 'include %s\n' "$KITTY_USER_CONF" >> "$KITTY_CONF" 2>/dev/null || true
fi
printf 'map f6 launch --type=background /bin/sh %s\n' "$CYCLE_HELPER" >> "$KITTY_CONF" 2>/dev/null || true

raise_window() {
    command -v hyprctl >/dev/null 2>&1 || return 0
    local ws
    if command -v jq >/dev/null 2>&1; then
        ws="$(hyprctl activeworkspace -j 2>/dev/null | jq -r '.id // empty' | head -n 1)"
    fi
    if [ -z "${ws:-}" ]; then
        ws="$(hyprctl activeworkspace -j 2>/dev/null | sed -n 's/.*"id": *\([0-9][0-9]*\).*/\1/p' | head -n 1)"
    fi
    [ -n "${ws:-}" ] || ws=1
    local cls
    for cls in afterflow afterflow-nocapture; do
        hyprctl dispatch "hl.dsp.window.move({ workspace = $ws, window = \"class:$cls\" })" >/dev/null 2>&1 || true
        hyprctl dispatch "hl.dsp.window.center({ window = \"class:$cls\" })" >/dev/null 2>&1 || true
        hyprctl dispatch "hl.dsp.window.bring_to_top({ window = \"class:$cls\" })" >/dev/null 2>&1 || true
        hyprctl dispatch "hl.dsp.window.alter_zorder({ mode = \"top\", window = \"class:$cls\" })" >/dev/null 2>&1 || true
        hyprctl dispatch "hl.dsp.focus({ window = \"class:$cls\" })" >/dev/null 2>&1 || true
    done
}

terminal_running() {
    if command -v hyprctl >/dev/null 2>&1; then
        if hyprctl clients -j 2>/dev/null | grep -q '"class": "afterflow'; then
            return 0
        fi
    fi
    if [ -r "$PIDFILE" ]; then
        local pid
        pid="$(cat "$PIDFILE" 2>/dev/null || true)"
        if [ -n "${pid:-}" ] && kill -0 "$pid" 2>/dev/null; then
            local args
            args="$(ps -p "$pid" -o args= 2>/dev/null || true)"
            case "$args" in
                *--class*afterflow*|*afterflow-terminal.sh*) return 0 ;;
            esac
        fi
        rm -f "$PIDFILE"
    fi
    return 1
}

if terminal_running; then
    if command -v jq >/dev/null 2>&1; then
        active_ws="$(hyprctl activeworkspace -j 2>/dev/null | jq -r '.id // empty' | head -n 1)"
        active_addr="$(hyprctl activewindow -j 2>/dev/null | jq -r '.address // empty' | head -n 1)"
        terminal_info="$(hyprctl clients -j 2>/dev/null | jq -r '.[] | select(.class == "afterflow" or .class == "afterflow-nocapture") | "\(.address) \(.workspace.id)"' | head -n 1)"
        terminal_addr="${terminal_info%% *}"
        terminal_ws="${terminal_info##* }"
        if [ -n "${terminal_addr:-}" ] && { [ "$terminal_addr" != "${active_addr:-}" ] || [ "$terminal_ws" != "${active_ws:-}" ]; }; then
            raise_window
            exit 0
        fi
    fi
    : > "$CLOSE"
    exit 0
fi

KITTY="$(command -v kitty || true)"
if [ -z "$KITTY" ]; then
    echo "kitty not found on path" >"$RUNDIR/kitty.log"
    exit 1
fi
nohup "$KITTY" --config "$KITTY_CONF" --title "After Dav" --class "$CLASS" --instance-group afterflow \
    -o confirm_os_window_close=0 -o close_on_child_death=yes \
    -o initial_window_width=100c -o initial_window_height=30c -o remember_window_size=no \
    /bin/bash "$0" --inside >"$RUNDIR/kitty.log" 2>&1 &
KITTY_PID=$!
printf '%s\n' "$KITTY_PID" > "$PIDFILE"
sleep 0.4

if command -v hyprctl >/dev/null 2>&1; then
    ( sleep 0.4; raise_window; sleep 0.7; raise_window ) &
fi
)SH";
    }

    void writeMacTerminalScript() {
        ensureMacRuntimeDir();
        std::ofstream outputFile(macTerminalCommandPath(), std::ios::trunc | std::ios::binary);
        if (!outputFile) {
            return;
        }

        std::string script = R"SH(#!/usr/bin/env bash
set -u

export PATH="/opt/homebrew/bin:/usr/local/bin:/usr/bin:/bin:/usr/sbin:/sbin:${PATH:-}"

RUNDIR="__AFTERFLOW_RUNDIR__"
LOG="$RUNDIR/terminal.log"
CLOSE="$RUNDIR/close"
PIDFILE="$RUNDIR/terminal.pid"
CYCLE="$RUNDIR/cycle-stage"

mkdir -p "$RUNDIR" 2>/dev/null || true
chmod 700 "$RUNDIR" 2>/dev/null || true
printf '%s\n' "$$" > "$PIDFILE"

clear
rm -f "$CLOSE"
printf '\033]0;After Dav\007'
printf '\n\033[1;38;5;141mAfter Dav\033[0m  predictive input buffer\n\n'

stty -echo -icanon min 1 time 0 2>/dev/null || true
tail -n 12 -F "$LOG" &
TAIL_PID=$!

cleanup() {
    kill "$TAIL_PID" 2>/dev/null || true
    wait "$TAIL_PID" 2>/dev/null || true
    rm -f "$CLOSE" "$PIDFILE"
    stty echo icanon 2>/dev/null || true
    osascript -e 'tell application "Terminal" to close (every window whose name contains "After Dav")' >/dev/null 2>&1 || true
}
trap 'exit 0' INT TERM HUP
trap cleanup EXIT

while true; do
    if [ -e "$CLOSE" ]; then
        rm -f "$CLOSE"
        exit 0
    fi
    if ! IFS= read -rsn1 -t 1 ch; then
        continue
    fi
    if [ "$ch" = $'\e' ]; then
        seq="$ch"
        while IFS= read -rsn1 -t 1 c; do
            seq+="$c"
            case "$seq" in
                $'\e[17~'|$'\e[17u'|$'\e[17;'*'~'|$'\e[17;'*'u')
                    printf 'cycle\n' > "$CYCLE"
                    break
                    ;;
                $'\e[20~'|$'\e[20;'*'~'|$'\e[20u'|$'\e[20;'*'u')
                    exit 0
                    ;;
            esac
            [ "${#seq}" -ge 16 ] && break
        done
    fi
done
)SH";

        std::string marker = "RUNDIR=\"__AFTERFLOW_RUNDIR__\"";
        auto replacement = "RUNDIR=" + shellQuote(macRuntimeDir().string());
        auto markerPosition = script.find(marker);
        if (markerPosition != std::string::npos) {
            script.replace(markerPosition, marker.size(), replacement);
        }
        outputFile << script;
        outputFile.close();

        std::error_code errorCode;
        std::filesystem::permissions(
            macTerminalCommandPath(),
            std::filesystem::perms::owner_all,
            std::filesystem::perm_options::replace,
            errorCode
        );
    }

    void writeWindowsTerminalPowerShell() {
        std::ofstream outputFile(windowsTerminalPowerShellPath(), std::ios::trunc | std::ios::binary);
        if (!outputFile) {
            return;
        }
        std::string script = R"PS($ErrorActionPreference = 'Stop'

$log = Join-Path $PSScriptRoot 'afterflow-terminal.log'
$trigger = Join-Path $PSScriptRoot 'afterflow-cycle-stage'
$pidFile = Join-Path $PSScriptRoot 'afterflow-terminal.pid'
$closeFile = Join-Path $PSScriptRoot 'afterflow-terminal.close'
$errorFile = Join-Path $PSScriptRoot 'afterflow-terminal.error'
$script:lastCycleAt = [DateTime]::MinValue
$script:closing = $false
$script:triggerPaths = @($trigger)
if ($env:TEMP) {
    $script:triggerPaths += (Join-Path $env:TEMP 'afterflow-cycle-stage')
}
$script:triggerPaths = @($script:triggerPaths | Select-Object -Unique)

Remove-Item -LiteralPath $closeFile -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath $errorFile -Force -ErrorAction SilentlyContinue
Set-Content -LiteralPath $pidFile -Value $PID -Encoding ASCII -NoNewline

$timer = $null
$form = $null
try {
    Add-Type -AssemblyName System.Windows.Forms
    Add-Type -AssemblyName System.Drawing

    [System.Windows.Forms.Application]::EnableVisualStyles()

    $form = New-Object System.Windows.Forms.Form
    $form.Text = 'After Dav'
    $form.StartPosition = [System.Windows.Forms.FormStartPosition]::CenterScreen
    $form.Size = New-Object System.Drawing.Size(1000, 700)
    $form.MinimumSize = New-Object System.Drawing.Size(480, 280)
    $form.BackColor = [System.Drawing.Color]::FromArgb(16, 17, 22)
    $form.ForeColor = [System.Drawing.Color]::FromArgb(230, 230, 235)
    $form.Font = New-Object System.Drawing.Font('Consolas', 11)
    $form.KeyPreview = $true
    $form.TopMost = $true
    $form.ShowInTaskbar = $true
    $form.WindowState = [System.Windows.Forms.FormWindowState]::Normal

    $text = New-Object System.Windows.Forms.RichTextBox
    $text.Dock = [System.Windows.Forms.DockStyle]::Fill
    $text.ReadOnly = $true
    $text.BorderStyle = [System.Windows.Forms.BorderStyle]::None
    $text.BackColor = [System.Drawing.Color]::FromArgb(16, 17, 22)
    $text.ForeColor = [System.Drawing.Color]::FromArgb(210, 235, 215)
    $text.Font = New-Object System.Drawing.Font('Consolas', 11)
    $text.WordWrap = $false
    $text.DetectUrls = $false
    $text.ScrollBars = [System.Windows.Forms.RichTextBoxScrollBars]::Vertical
    $text.TabStop = $true
    $form.Controls.Add($text)

    $text.Text = "After Dav  predictive input buffer`r`n`r`n"

    $script:lastLength = 0
    $script:share = [System.IO.FileShare]::ReadWrite -bor [System.IO.FileShare]::Delete

    $keyHandler = {
        param($sender, $eventArgs)
        if ($eventArgs.KeyCode -eq [System.Windows.Forms.Keys]::F6) {
            $eventArgs.SuppressKeyPress = $true
            $eventArgs.Handled = $true
            $now = [DateTime]::UtcNow
            if (($now - $script:lastCycleAt).TotalMilliseconds -ge 120) {
                $script:lastCycleAt = $now
                foreach ($path in $script:triggerPaths) {
                    try {
                        [System.IO.File]::WriteAllText($path, 'cycle', [System.Text.Encoding]::ASCII)
                    }
                    catch {
                    }
                }
            }
        }
        elseif ($eventArgs.KeyCode -eq [System.Windows.Forms.Keys]::F9) {
            $eventArgs.SuppressKeyPress = $true
            $eventArgs.Handled = $true
            if (-not $script:closing) {
                $script:closing = $true
                $form.Close()
            }
        }
    }

    $previewKeyHandler = {
        param($sender, $eventArgs)
        if ($eventArgs.KeyCode -eq [System.Windows.Forms.Keys]::F6 -or $eventArgs.KeyCode -eq [System.Windows.Forms.Keys]::F9) {
            $eventArgs.IsInputKey = $true
        }
    }

    $form.Add_KeyDown($keyHandler)
    $form.Add_PreviewKeyDown($previewKeyHandler)
    $text.Add_KeyDown($keyHandler)
    $text.Add_PreviewKeyDown($previewKeyHandler)

    $timer = New-Object System.Windows.Forms.Timer
    $timer.Interval = 100
    $timer.Add_Tick({
        if (Test-Path -LiteralPath $closeFile) {
            Remove-Item -LiteralPath $closeFile -Force -ErrorAction SilentlyContinue
            $form.Close()
            return
        }

        if (-not (Test-Path -LiteralPath $log)) {
            return
        }

        $item = Get-Item -LiteralPath $log -ErrorAction SilentlyContinue
        if (-not $item) {
            return
        }
        if ($item.Length -lt $script:lastLength) {
            $script:lastLength = 0
        }
        if ($item.Length -eq $script:lastLength) {
            return
        }

        try {
            $stream = [System.IO.File]::Open($log, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, $script:share)
        }
        catch {
            return
        }
        try {
            [void]$stream.Seek($script:lastLength, [System.IO.SeekOrigin]::Begin)
            $count = [int][Math]::Min([int64]($item.Length - $script:lastLength), [int64]65536)
            if ($count -le 0) {
                return
            }
            $buffer = New-Object byte[] $count
            $read = $stream.Read($buffer, 0, $count)
            if ($read -le 0) {
                return
            }
            $script:lastLength += $read
            $chunk = [System.Text.Encoding]::UTF8.GetString($buffer, 0, $read)
            if ($chunk.Length -gt 0) {
                $text.AppendText($chunk)
                $text.SelectionStart = $text.TextLength
                $text.ScrollToCaret()
            }
        }
        catch {
            return
        }
        finally {
            $stream.Dispose()
        }
    })
    $timer.Start()

    $form.Add_Shown({
        [void]$form.Activate()
        $form.BringToFront()
        [void]$text.Focus()
    })

    [System.Windows.Forms.Application]::Run($form)
}
catch {
    $_ | Out-String | Set-Content -LiteralPath $errorFile -Encoding UTF8 -ErrorAction SilentlyContinue
}
finally {
    if ($timer) {
        $timer.Stop()
    }
    Remove-Item -LiteralPath $pidFile -Force -ErrorAction SilentlyContinue
    Remove-Item -LiteralPath $closeFile -Force -ErrorAction SilentlyContinue
}
)PS";

#ifdef _WIN32
        auto logName = "'" + g_windowsTerminalLogFileName + "'";
        auto logPosition = script.find("'afterflow-terminal.log'");
        if (logPosition != std::string::npos) {
            script.replace(logPosition, std::string("'afterflow-terminal.log'").size(), logName);
        }
#endif
        outputFile << script;
    }

    void writeWindowsTerminalScript() {
        writeWindowsTerminalPowerShell();

        std::error_code legacyErrorCode;
        std::filesystem::remove(windowsTerminalLegacyBatchPath(), legacyErrorCode);

        std::ofstream outputFile(windowsTerminalScriptPath(), std::ios::trunc | std::ios::binary);
        if (!outputFile) {
            return;
        }

        outputFile << "Set fso = CreateObject(\"Scripting.FileSystemObject\")\r\n"
                      "scriptDir = fso.GetParentFolderName(WScript.ScriptFullName)\r\n"
                      "ps = fso.BuildPath(fso.GetSpecialFolder(1).Path, \"WindowsPowerShell\\v1.0\\powershell.exe\")\r\n"
                      "q = Chr(34)\r\n"
                      "command = q & ps & q & \" -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File \" & q & scriptDir & \"\\afterflow-terminal.ps1\" & q\r\n"
                      "CreateObject(\"WScript.Shell\").Run command, 0, False\r\n";
    }

    void writeTerminalScript() {
        if (hostOS() == HostOS::Linux) {
            writeWineTerminalScript();
        }
        else if (hostOS() == HostOS::Mac) {
            writeMacTerminalScript();
        }
        else {
            writeWindowsTerminalScript();
        }
    }

#ifdef _WIN32
    void closeTerminalLog() {
        std::lock_guard<std::mutex> ioLock(g_terminalLogIoMutex);
        if (g_terminalLogHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(g_terminalLogHandle);
            g_terminalLogHandle = INVALID_HANDLE_VALUE;
        }
    }
#endif

    void removeLegacyTerminalLogs() {
        if (isMobileHost()) {
            return;
        }
        if (hostOS() == HostOS::Mac) {
            return;
        }
        if (hostOS() == HostOS::Windows) {
            auto directory = tempDirectory();
            if (!directory.empty()) {
                std::error_code errorCode;
                std::filesystem::remove(directory / "afterflow-terminal.log", errorCode);
            }
            return;
        }
        auto legacyRuntimeDirectory = std::filesystem::path("Z:\\tmp") / ("afterflow-" + wineUser());
        if (wineRuntimeDir() == legacyRuntimeDirectory) {
            return;
        }
        for (auto const* fileName : { "terminal.log", "watch.log", "kitty.log" }) {
            std::error_code errorCode;
            std::filesystem::remove(legacyRuntimeDirectory / fileName, errorCode);
        }
    }

#ifdef _WIN32
    void resetWindowsTerminalState() {
        std::error_code errorCode;
        std::filesystem::remove(windowsTerminalPidPath(), errorCode);
        std::filesystem::remove(windowsTerminalClosePath(), errorCode);
        std::filesystem::remove(windowsTerminalErrorPath(), errorCode);
    }
#endif

    void resetTerminalLog() {
        if (isMobileHost()) {
            return;
        }
        {
            auto& worker = logWorker();
            std::lock_guard<std::mutex> lock(worker.mutex);
            worker.path.clear();
        }
        writeTerminalFlags();
        if (hostOS() == HostOS::Linux) {
            ensureWineRuntimeDir();
            auto logPath = terminalLogPath();
            std::ofstream outputFile(logPath, std::ios::trunc);
            outputFile.close();
            std::error_code errorCode;
            std::filesystem::permissions(
                logPath,
                std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                std::filesystem::perm_options::replace,
                errorCode
            );
        }
        else if (hostOS() == HostOS::Mac) {
            ensureMacRuntimeDir();
            auto logPath = terminalLogPath();
            std::ofstream outputFile(logPath, std::ios::trunc);
            outputFile.close();
            std::error_code errorCode;
            std::filesystem::permissions(
                logPath,
                std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
                std::filesystem::perm_options::replace,
                errorCode
            );
        }
        else {
#ifdef _WIN32
            g_windowsTerminalLogFileName = fmt::format("afterflow-terminal-{}.log", GetCurrentProcessId());
            closeTerminalLog();
            resetWindowsTerminalState();
            auto logPath = terminalLogPath().wstring();
            HANDLE const logHandle = CreateFileW(
                logPath.c_str(),
                GENERIC_WRITE | DELETE,
                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                nullptr,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
                nullptr
            );
            {
                std::lock_guard<std::mutex> ioLock(g_terminalLogIoMutex);
                g_terminalLogHandle = logHandle;
            }
            if (logHandle == INVALID_HANDLE_VALUE) {
                log::warn("could not create volatile terminal log (error {})", GetLastError());
            }
#endif
        }

        writeTerminalScript();
    }

    void pushRecentLog(std::string const& message) {
        std::lock_guard<std::mutex> lock(g_recentLogMutex);
        g_recentLog.push_back(message);
        while (g_recentLog.size() > RECENT_LOG_CAPACITY) {
            g_recentLog.pop_front();
        }
    }

    std::vector<std::string> recentLogSnapshot() {
        std::lock_guard<std::mutex> lock(g_recentLogMutex);
        return std::vector<std::string>(g_recentLog.begin(), g_recentLog.end());
    }

    void writeLogChunk(std::string const& chunk) {
        if (hostOS() == HostOS::Linux || hostOS() == HostOS::Mac) {
            std::filesystem::path path;
            {
                auto& worker = logWorker();
                std::lock_guard<std::mutex> lock(worker.mutex);
                path = worker.path;
            }
            if (path.empty()) {
                return;
            }
            std::ofstream outputFile(path, std::ios::app);
            if (outputFile) {
                outputFile << chunk << std::flush;
            }
            return;
        }

#ifdef _WIN32
        std::lock_guard<std::mutex> ioLock(g_terminalLogIoMutex);
        if (g_terminalLogHandle == INVALID_HANDLE_VALUE) {
            return;
        }
        DWORD bytesWritten = 0;
        WriteFile(g_terminalLogHandle, chunk.data(), static_cast<DWORD>(chunk.size()), &bytesWritten, nullptr);
#endif
    }

    void logWorkerLoop() {
        auto& worker = logWorker();
        std::vector<std::string> batch;
        for (;;) {
            {
                std::unique_lock<std::mutex> lock(worker.mutex);
                worker.wake.wait(lock, [&] { return !worker.pending.empty(); });
                batch.swap(worker.pending);
            }
            std::string chunk;
            for (auto const& line : batch) {
                chunk += "[after dav] ";
                chunk += line;
                chunk += '\n';
            }
            batch.clear();
            writeLogChunk(chunk);
            std::this_thread::sleep_for(std::chrono::milliseconds(40));
        }
    }

    void appendTerminalLog(std::string const& message) {
        pushRecentLog(message);
        if (isMobileHost()) {
            return;
        }
        auto& worker = logWorker();
        std::lock_guard<std::mutex> lock(worker.mutex);
        if (worker.path.empty() && (hostOS() == HostOS::Linux || hostOS() == HostOS::Mac)) {
            worker.path = terminalLogPath();
        }
        if (!worker.started) {
            worker.started = true;
            std::thread(logWorkerLoop).detach();
        }
        if (worker.pending.size() > 2000) {
            worker.pending.erase(worker.pending.begin(), worker.pending.begin() + 1000);
        }
        worker.pending.push_back(message);
        worker.wake.notify_one();
    }

    template <class... Args>
    void say(fmt::format_string<Args...> formatString, Args&&... arguments) {
        auto message = fmt::format(formatString, std::forward<Args>(arguments)...);
        appendTerminalLog(message);
    }

    std::string keybindList(std::string_view settingName) {
        auto keybinds = Mod::get()->getSettingValue<std::vector<Keybind>>(settingName);
        if (keybinds.empty()) {
            return "unbound";
        }
        std::string outputText;
        for (auto const& keybind : keybinds) {
            if (!outputText.empty()) {
                outputText += " / ";
            }
            outputText += keybind.toString();
        }
        return outputText;
    }

    std::string lowercaseText(std::string text) {
        for (auto& character : text) {
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        }
        return text;
    }

    std::string stageKey() {
        return lowercaseText(keybindList(KEYBIND_STAGE));
    }

    std::string panelKey() {
        return lowercaseText(keybindList(KEYBIND_TERMINAL));
    }

    void finishKeybindIntro() {
        Mod::get()->setSavedValue(KEYBIND_INTRO_DONE, true);
        (void)Mod::get()->saveData();
    }

    bool showKeybindIntro() {
        if (Mod::get()->getSavedValue<bool>(KEYBIND_INTRO_DONE, false)) {
            return false;
        }
        auto* menuScene = CCScene::get();
        if (!menuScene || !childByType<MenuLayer>(menuScene)) {
            return false;
        }

        if (childByType<FLAlertLayer>(menuScene)) {
            static bool isWaiting = false;
            static int attemptCount = 0;
            if (!isWaiting && attemptCount < 20) {
                isWaiting = true;
                ++attemptCount;
                menuScene->runAction(CCSequence::create(
                    CCDelayTime::create(0.75f),
                    CallFuncExt::create([] {
                        isWaiting = false;
                        showKeybindIntro();
                    }),
                    nullptr
                ));
            }
            return false;
        }

        bool const es = Mod::get()->getSettingValue<std::string>("ui-language") == "es";
        std::string contentText;
        if (isMobileHost()) {
            contentText = es
                ? "Toca el logo flotante de After Dav para abrir el panel de control.\n\n"
                  "Usa las flechas de etapa o los segmentos numerados para cambiar de etapa.\n\n"
                  "Arrastra el logo de After Dav para moverlo a donde quieras."
                : "Tap the floating After Dav logo to open the control deck.\n\n"
                  "Use the stage arrows or numbered segments to change stages.\n\n"
                  "Drag the After Dav logo anywhere to move it.";
        }
        else {
            contentText = es
                ? fmt::format(
                    "After Dav usa los atajos de Geode, asi que ambos controles se pueden cambiar.\n\n"
                    "{}  abrir el panel de control\n{}  cambiar de etapa\n\n"
                    "Puedes configurarlos en los ajustes del mod de Geode o en su ventana de atajos.",
                    panelKey(),
                    stageKey())
                : fmt::format(
                    "After Dav uses Geode keybinds, so both controls can be changed.\n\n"
                    "{}  open control deck\n{}  cycle stage\n\n"
                    "You can set these in Geode's mod settings or keybind popup.",
                    panelKey(),
                    stageKey());
        }
        createQuickPopup(
            es ? "Controles de After Dav" : "After Dav controls",
            contentText,
            es ? "Esta bien asi" : "Defaults are fine",
            es ? "Abrir ajustes" : "Open settings",
            [](FLAlertLayer*, bool openSettingsOnStart) {
                finishKeybindIntro();
                if (openSettingsOnStart) {
                    Loader::get()->queueInMainThread([] {
                        openSettingsPopup(Mod::get());
                    });
                }
            }
        );
        return true;
    }

    void setupKeybinds() {
        listenForKeybindSettingPresses(KEYBIND_STAGE, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                cycleStage(1);
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_SPAM, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                spamToggle();
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_TERMINAL, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                toggleAfterflowPanel();
            }
            return true;
        });
    }

    constexpr char const* LATEST_RELEASE_API_URL =
        "https://api.github.com/repos/davstudiotm-sketch/afterflow/releases/latest";
    constexpr char const* RELEASE_URL_PREFIX =
        "https://github.com/davstudiotm-sketch/afterflow/releases/tag/";
#if GEODE_COMP_GD_VERSION >= 22091
    constexpr char const* UPDATE_ASSET_URL =
        "https://github.com/davstudiotm-sketch/afterflow/releases/latest/download/after.dav.geode";
#else
    constexpr char const* UPDATE_ASSET_URL =
        "https://github.com/davstudiotm-sketch/afterflow/releases/latest/download/after.dav-2.2081.geode";
#endif

    std::string cleanVersion(std::string versionText) {
        auto isWhitespace = [](char character) {
            return std::isspace(static_cast<unsigned char>(character)) != 0;
        };
        while (!versionText.empty() && isWhitespace(versionText.front())) {
            versionText.erase(versionText.begin());
        }
        while (!versionText.empty() && isWhitespace(versionText.back())) {
            versionText.pop_back();
        }
        versionText = versionText.substr(0, versionText.find_first_of(" \t\r\n"));
        if (!versionText.empty() && (versionText.front() == 'v' || versionText.front() == 'V')) {
            versionText.erase(versionText.begin());
        }
        for (auto& character : versionText) {
            character = static_cast<char>(std::tolower(static_cast<unsigned char>(character)));
        }
        return versionText;
    }

    std::string padVersion(std::string version) {
        auto dots = std::count(version.begin(), version.end(), '.');
        for (; dots < 2; ++dots) {
            version += ".0";
        }
        return version;
    }

    bool isNewerVersion(std::string const& latestVersion, std::string const& installedVersion) {
        auto parsedLatestVersion = VersionInfo::parse(padVersion(latestVersion));
        auto parsedInstalledVersion = VersionInfo::parse(padVersion(installedVersion));
        if (!parsedLatestVersion.isOk() || !parsedInstalledVersion.isOk()) {
            return false;
        }
        return parsedInstalledVersion.unwrap() < parsedLatestVersion.unwrap();
    }

    constexpr char const* SKIPPED_UPDATE_KEY = "skipped-update";

    constexpr float UPDATE_PANEL_WIDTH = 520.f;
    constexpr float UPDATE_PANEL_HEIGHT = 156.f;
    constexpr float UPDATE_BAR_WIDTH = 420.f;
    constexpr float UPDATE_BAR_HEIGHT = 16.f;
    constexpr float UPDATE_BAR_Y = -18.f;

    class UpdateOverlayLayer : public cocos2d::CCLayerColor {
    public:
        static UpdateOverlayLayer* create() {
            auto layer = new UpdateOverlayLayer();
            if (layer && layer->init()) {
                layer->autorelease();
                return layer;
            }
            CC_SAFE_DELETE(layer);
            return nullptr;
        }

        bool init() override {
            if (!CCLayerColor::initWithColor(ccc4(6, 8, 12, 210))) {
                return false;
            }
            this->setTouchEnabled(true);
            this->setKeypadEnabled(true);
            return true;
        }

        void registerWithTouchDispatcher() override {
            cocos2d::CCTouchDispatcher::get()->addTargetedDelegate(this, -500, true);
        }
        bool ccTouchBegan(cocos2d::CCTouch*, cocos2d::CCEvent*) override { return true; }
        void ccTouchMoved(cocos2d::CCTouch*, cocos2d::CCEvent*) override {}
        void ccTouchEnded(cocos2d::CCTouch*, cocos2d::CCEvent*) override {}
        void ccTouchCancelled(cocos2d::CCTouch*, cocos2d::CCEvent*) override {}
        void keyBackClicked() override {}
    };

    struct UpdateOverlayState {
        UpdateOverlayLayer* layer = nullptr;
        cocos2d::CCLabelBMFont* statusLabel = nullptr;
        cocos2d::CCLabelBMFont* hintLabel = nullptr;
        cocos2d::CCDrawNode* barFill = nullptr;
        bool isActive = false;
        std::chrono::steady_clock::time_point startTime = std::chrono::steady_clock::now();
    } updateOverlay;

    void setUpdateOverlayText(std::string const& text) {
        if (updateOverlay.statusLabel) {
            updateOverlay.statusLabel->setString(text.c_str());
        }
    }

    void setUpdateBar(float fraction) {
        if (!updateOverlay.barFill) {
            return;
        }
        float clamped = std::max(0.f, std::min(1.f, fraction));
        updateOverlay.barFill->clear();
        float filledWidth = UPDATE_BAR_WIDTH * clamped;
        if (filledWidth > 0.5f) {
            updateOverlay.barFill->drawRect(
                cocos2d::CCRect(0.f, -UPDATE_BAR_HEIGHT * 0.5f, filledWidth, UPDATE_BAR_HEIGHT),
                ccc4f(0.52f, 0.84f, 0.72f, 1.f),
                0.f,
                ccc4f(0.f, 0.f, 0.f, 0.f)
            );
        }
    }

    void hideUpdateOverlay() {
        updateOverlay.isActive = false;
        if (updateOverlay.layer) {
            updateOverlay.layer->removeFromParentAndCleanup(true);
        }
        updateOverlay.layer = nullptr;
        updateOverlay.statusLabel = nullptr;
        updateOverlay.hintLabel = nullptr;
        updateOverlay.barFill = nullptr;
    }

    void failUpdateDownload(std::string const& message) {
        hideUpdateOverlay();
        log::warn("after dav update failed: {}", message);
        FLAlertLayer::create("update failed", message.c_str(), "ok")->show();
    }

    void showUpdateOverlay() {
        auto* scene = cocos2d::CCScene::get();
        if (!scene || typeinfo_cast<CCTransitionScene*>(scene) || updateOverlay.layer) {
            return;
        }
        auto* layer = UpdateOverlayLayer::create();
        if (!layer) {
            return;
        }
        updateOverlay.layer = layer;

        auto winSize = cocos2d::CCDirector::get()->getWinSize();
        layer->setContentSize(winSize);
        layer->ignoreAnchorPointForPosition(false);
        layer->setAnchorPoint(CCPoint(0.f, 0.f));
        layer->setPosition(CCPoint(0.f, 0.f));
        scene->addChild(layer, 9999);

        auto* root = cocos2d::CCNode::create();
        root->setPosition(CCPoint(winSize.width * 0.5f, winSize.height * 0.5f));
        layer->addChild(root, 1);

        if (auto* panel = cocos2d::CCDrawNode::create()) {
            panel->drawRect(
                cocos2d::CCRect(
                    -UPDATE_PANEL_WIDTH * 0.5f,
                    -UPDATE_PANEL_HEIGHT * 0.5f,
                    UPDATE_PANEL_WIDTH,
                    UPDATE_PANEL_HEIGHT
                ),
                ccc4f(0.09f, 0.11f, 0.15f, 0.97f),
                0.f,
                ccc4f(0.f, 0.f, 0.f, 0.f)
            );
            root->addChild(panel, 1);
        }

        auto* title = cocos2d::CCLabelBMFont::create("updating after dav", "bigFont.fnt");
        if (title) {
            title->setScale(0.62f);
            title->setPosition(CCPoint(0.f, 46.f));
            root->addChild(title, 2);
        }

        updateOverlay.statusLabel = cocos2d::CCLabelBMFont::create("Preparing download...", "bigFont.fnt");
        if (updateOverlay.statusLabel) {
            updateOverlay.statusLabel->setScale(0.44f);
            updateOverlay.statusLabel->setPosition(CCPoint(0.f, 8.f));
            root->addChild(updateOverlay.statusLabel, 2);
        }

        if (auto* track = cocos2d::CCDrawNode::create()) {
            track->drawRect(
                cocos2d::CCRect(-UPDATE_BAR_WIDTH * 0.5f, -UPDATE_BAR_HEIGHT * 0.5f, UPDATE_BAR_WIDTH, UPDATE_BAR_HEIGHT),
                ccc4f(1.f, 1.f, 1.f, 0.12f),
                0.f,
                ccc4f(0.f, 0.f, 0.f, 0.f)
            );
            track->setPosition(CCPoint(0.f, UPDATE_BAR_Y));
            root->addChild(track, 2);
        }

        updateOverlay.barFill = cocos2d::CCDrawNode::create();
        if (updateOverlay.barFill) {
            updateOverlay.barFill->setPosition(CCPoint(-UPDATE_BAR_WIDTH * 0.5f, UPDATE_BAR_Y));
            root->addChild(updateOverlay.barFill, 3);
        }

        updateOverlay.hintLabel = cocos2d::CCLabelBMFont::create("do not close the game", "goldFont.fnt");
        if (updateOverlay.hintLabel) {
            updateOverlay.hintLabel->setScale(0.46f);
            updateOverlay.hintLabel->setPosition(CCPoint(0.f, -52.f));
            root->addChild(updateOverlay.hintLabel, 2);
        }

        setUpdateBar(0.f);
    }

    void updateUpdateOverlay(size_t downloaded, size_t total) {
        if (!updateOverlay.isActive) {
            return;
        }
        double elapsed = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - updateOverlay.startTime
        ).count();
        double downloadedMb = static_cast<double>(downloaded) / (1024.0 * 1024.0);
        double totalMb = static_cast<double>(total) / (1024.0 * 1024.0);
        double speed = elapsed > 0.25 ? downloadedMb / elapsed : 0.0;
        float percent = total > 0
            ? static_cast<float>(downloaded) * 100.f / static_cast<float>(total)
            : 0.f;

        setUpdateOverlayText(fmt::format(
            "Downloading: {:.0f}% ({:.1f} MB / {:.1f} MB) @ {:.1f} MB/s",
            percent,
            downloadedMb,
            totalMb,
            speed
        ));
        setUpdateBar(total > 0
            ? static_cast<float>(downloaded) / static_cast<float>(total)
            : 0.f);
    }

    void startUpdateDownload(std::string const& latestVersion) {
        if (updateOverlay.isActive) {
            return;
        }
        updateOverlay.isActive = true;
        updateOverlay.startTime = std::chrono::steady_clock::now();
        showUpdateOverlay();

        std::string assetUrl = UPDATE_ASSET_URL;
        say("downloading update from {} (target v{})", assetUrl, latestVersion);

        auto request = web::WebRequest();
        request.userAgent("Afterflow-Updater");
#ifdef AFTERFLOW_LEGACY_GEODE
        request.timeout(std::chrono::seconds(120));
#else
        request.timeout(asp::Duration::fromSecs(120));
#endif
        request.onProgress([](web::WebProgress const& progress) {
            size_t downloaded = progress.downloaded();
            size_t total = progress.downloadTotal();
            geode::queueInMainThread([downloaded, total] {
                updateUpdateOverlay(downloaded, total);
            });
        });

        async::spawn(
            request.get(assetUrl),
            [latestVersion](web::WebResponse response) {
                if (!response.ok()) {
                    int code = response.code();
                    geode::queueInMainThread([code] {
                        failUpdateDownload(fmt::format("download failed (http {})", code));
                    });
                    return;
                }

                ByteVector bytes = response.data();
                if (bytes.empty()) {
                    geode::queueInMainThread([] {
                        failUpdateDownload("download failed: empty response");
                    });
                    return;
                }

                geode::queueInMainThread([bytes, latestVersion] {
                    setUpdateOverlayText("Installing... Please wait.");
                    setUpdateBar(1.f);

                    auto packagePath = Mod::get()->getPackagePath();
                    auto writeResult = geode::utils::file::writeBinarySafe(packagePath, bytes);
                    if (!writeResult.isOk()) {
                        failUpdateDownload(fmt::format("could not write update file: {}", writeResult.unwrapErr()));
                        return;
                    }

                    Mod::get()->setSavedValue<std::string>(SKIPPED_UPDATE_KEY, latestVersion);
                    (void)Mod::get()->saveData();

                    setUpdateOverlayText("Update complete! Restarting in 3 seconds...");
                    if (updateOverlay.hintLabel) {
                        updateOverlay.hintLabel->setString("the game will reopen");
                    }
                    if (updateOverlay.layer) {
                        updateOverlay.layer->runAction(CCSequence::create(
                            cocos2d::CCDelayTime::create(3.f),
                            CallFuncExt::create([] {
                                geode::utils::game::restart(true);
                            }),
                            nullptr
                        ));
                    }
                });
            }
        );
    }



    bool updateSpanish() {
        return Mod::get()->getSettingValue<std::string>("ui-language") == "es";
    }


    struct LastSession {
        bool crashed = false;
        bool noticeShown = false;
        std::string crashLogName;
        std::string crashLogHead;
    } lastSession;

    std::string readFileHead(std::filesystem::path const& path, int maxLines, size_t maxLineChars) {
        std::ifstream file(path);
        std::string result;
        std::string line;
        for (int count = 0; count < maxLines && std::getline(file, line); ++count) {
            if (line.size() > maxLineChars) {
                line.resize(maxLineChars);
            }
            result += line;
            result += '\n';
        }
        return result;
    }

    void detectLastSessionCrash() {
        auto* mod = Mod::get();
        auto const nowSeconds = static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()
        ).count());
        auto const previousLaunch = mod->getSavedValue<int64_t>("last-launch-time", 0);
        mod->setSavedValue<int64_t>("last-launch-time", nowSeconds);
        (void)mod->saveData();
        if (previousLaunch <= 0 || previousLaunch > nowSeconds) {
            return;
        }
        std::error_code errorCode;
        std::filesystem::path directory;
        try {
            directory = std::filesystem::path(dirs::getCrashlogsDir().string());
        }
        catch (...) {
            return;
        }
        if (!std::filesystem::is_directory(directory, errorCode)) {
            return;
        }
        auto const windowSeconds = nowSeconds - previousLaunch;
        auto const fileNow = std::filesystem::file_time_type::clock::now();
        int64_t newestAge = -1;
        std::filesystem::path newestPath;
        for (auto const& entry : std::filesystem::directory_iterator(directory, errorCode)) {
            std::error_code entryError;
            if (!entry.is_regular_file(entryError)) {
                continue;
            }
            auto const written = std::filesystem::last_write_time(entry.path(), entryError);
            if (entryError) {
                continue;
            }
            auto const age = static_cast<int64_t>(std::chrono::duration_cast<std::chrono::seconds>(fileNow - written).count());
            if (age < 0 || age > windowSeconds) {
                continue;
            }
            if (newestAge < 0 || age < newestAge) {
                newestAge = age;
                newestPath = entry.path();
            }
        }
        if (newestAge < 0) {
            return;
        }
        lastSession.crashed = true;
        try {
            lastSession.crashLogName = newestPath.filename().string();
        }
        catch (...) {
            lastSession.crashLogName = "crash log";
        }
        lastSession.crashLogHead = readFileHead(newestPath, 30, 220);
        log::warn("after dav: the last session ended in a crash ({})", lastSession.crashLogName);
    }

    std::string buildDiagnostics() {
        auto* mod = Mod::get();
        std::string out;
        out += "after dav diagnostics\n";
        out += fmt::format("after dav: v{}\n", mod->getVersion().toVString());
        out += fmt::format("geode: {} | game: {}\n", Loader::get()->getVersion().toVString(), Loader::get()->getGameVersion());
#ifdef GEODE_PLATFORM_NAME
        out += fmt::format("platform: {} | host: {} ({})\n", GEODE_PLATFORM_NAME, hostOSName(), hostOSDescription());
#else
        out += fmt::format("host: {} ({})\n", hostOSName(), hostOSDescription());
#endif
        if (auto* cocosDirector = CCDirector::get()) {
            auto const winSize = cocosDirector->getWinSize();
            auto const pixelSize = cocosDirector->getWinSizeInPixels();
            double const interval = cocosDirector->getAnimationInterval();
            out += fmt::format(
                "screen: {:.0f}x{:.0f} pts, {:.0f}x{:.0f} px | target {:.0f} fps\n",
                winSize.width, winSize.height, pixelSize.width, pixelSize.height,
                interval > 0.0 ? 1.0 / interval : 0.0
            );
        }
        out += fmt::format("frame lateness: {:.2f} | protection scale: {:.2f}\n", frameGuard.lateness, frameGuard.scale);
        out += fmt::format("last session: {}\n", lastSession.crashed ? "crashed" : "ok");
        out += fmt::format("stage: {} | orb buffer: {} ({}t)\n", stageText(), state.orbBufferEnabled ? "on" : "off", state.orbBufferTicks);

        out += "settings:\n";
        auto addBool = [&](char const* key) {
            out += fmt::format("  {}: {}\n", key, mod->getSettingValue<bool>(key) ? "on" : "off");
        };
        auto addInt = [&](char const* key) {
            out += fmt::format("  {}: {}\n", key, mod->getSettingValue<int64_t>(key));
        };
        auto addNumber = [&](char const* key) {
            out += fmt::format("  {}: {:g}\n", key, mod->getSettingValue<double>(key));
        };
        auto addText = [&](char const* key) {
            out += fmt::format("  {}: {}\n", key, mod->getSettingValue<std::string>(key));
        };
        for (auto const* key : { "spam-enabled", "spam-quick-start", "spam-match-speed", "spam-go-straight", "spam-ufo-straight",
                                 "ui-sounds", "ui-glow", "ui-glass", "potato-mode", "mini-mode", "perf-protection", "update-check",
                                 "click-sound-enabled", "click-sound-release",
                                 "simple-mode", "simple-particles-player", "simple-particles-effects", "simple-particles-level",
                                 "simple-trail-icon", "simple-trail-fade", "simple-wave", "simple-rings", "simple-impacts",
                                 "simple-spawn", "simple-culling" }) {
            addBool(key);
        }
        for (auto const* key : { "spam-trigger-cps", "spam-hold-percent", "spam-wave-angle", "click-sound" }) {
            addInt(key);
        }
        for (auto const* key : { "ui-panel-scale", "ui-font-scale", "mini-opacity", "ui-sounds-volume", "click-sound-volume" }) {
            addNumber(key);
        }
        for (auto const* key : { "ui-language", "spam-wave-path" }) {
            addText(key);
        }
        if (isMobileHost()) {
            for (auto const* key : { "mobile-floating-button", "mobile-launcher-glass", "mobile-launcher-glow",
                                     "mobile-long-phone-mode", "mobile-hide-pause-button", "mobile-button-all-modes" }) {
                addBool(key);
            }
            addNumber("mobile-launcher-opacity");
            addNumber("mobile-launcher-size");
        }
        else {
            out += fmt::format("  terminal-enabled: {}\n", isTerminalEnabled() ? "on" : "off");
        }
        out += fmt::format("  skipped update: {}\n", mod->getSavedValue<std::string>(SKIPPED_UPDATE_KEY, "none").empty()
            ? "none" : mod->getSavedValue<std::string>(SKIPPED_UPDATE_KEY, "none"));

        {
            size_t enabledCount = 0;
            std::string list;
            for (auto* other : Loader::get()->getAllMods()) {
                if (!other || !other->isLoaded()) {
                    continue;
                }
                ++enabledCount;
                if (enabledCount <= 80) {
                    list += fmt::format("  {} {}\n", other->getID(), other->getVersion().toVString());
                }
            }
            out += fmt::format("enabled mods ({}):\n{}", enabledCount, list);
            if (enabledCount > 80) {
                out += "  ...\n";
            }
        }

        if (lastSession.crashed) {
            out += fmt::format("last crash log: {}\n{}", lastSession.crashLogName, lastSession.crashLogHead);
        }

        auto logs = recentLogSnapshot();
        constexpr size_t LOG_TAIL_LINES = 60;
        size_t const first = logs.size() > LOG_TAIL_LINES ? logs.size() - LOG_TAIL_LINES : 0;
        out += fmt::format("recent log ({} lines):\n", logs.size() - first);
        for (size_t index = first; index < logs.size(); ++index) {
            out += logs[index];
            out += '\n';
        }
        return out;
    }

    bool copyDiagnosticsToClipboard() {
        auto text = buildDiagnostics();
        bool const ok = geode::utils::clipboard::write(text.c_str());
        say("diagnostics {} ({} chars)", ok ? "copied" : "copy failed", text.size());
        return ok;
    }

    bool showCrashNotice() {
        if (!lastSession.crashed || lastSession.noticeShown) {
            return false;
        }
        auto* menuScene = CCScene::get();
        if (!menuScene || !childByType<MenuLayer>(menuScene) || childByType<FLAlertLayer>(menuScene)) {
            return false;
        }
        lastSession.noticeShown = true;
        bool const es = updateSpanish();
        createQuickPopup(
            "after dav",
            es ? "la ultima vez el juego se cerro por un crash.\n\nsi quieres ayuda, toca copiar y manda el diagnostico al desarrollador (version, dispositivo, ajustes y ultimas lineas del registro)."
               : "the game crashed the last time it was open.\n\nif you want help, press copy and send the diagnostics to the developer (version, device, settings and the last log lines).",
            es ? "cerrar" : "close",
            es ? "copiar" : "copy",
            [](FLAlertLayer*, bool doCopy) {
                if (doCopy) {
                    copyDiagnosticsToClipboard();
                }
                if (auto* menuScene = CCScene::get()) {
                    menuScene->runAction(CCSequence::create(
                        CCDelayTime::create(0.3f),
                        CallFuncExt::create([] { showKeybindIntro(); }),
                        nullptr
                    ));
                }
            }
        );
        return true;
    }

    void showStartupNotice() {
        if (!showCrashNotice()) {
            showKeybindIntro();
        }
    }

    struct UpdateNotice {
        bool isShown = false;
        std::string urlText;
        std::string installedVersion;
        std::string latestVersion;
        std::string notes;
    } pendingUpdateNotice;

    bool updateChecksEnabled() {
        return Mod::get()->getSettingValue<bool>("update-check");
    }

    std::string cleanReleaseNotes(std::string const& raw) {
        std::vector<std::string> lines;
        {
            size_t at = 0;
            while (at <= raw.size()) {
                size_t next = raw.find('\n', at);
                if (next == std::string::npos) {
                    next = raw.size();
                }
                lines.push_back(raw.substr(at, next - at));
                at = next + 1;
            }
        }
        auto trim = [](std::string& text) {
            while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
                text.pop_back();
            }
            size_t first = 0;
            while (first < text.size() && std::isspace(static_cast<unsigned char>(text[first]))) {
                ++first;
            }
            text.erase(0, first);
        };
        auto eraseAll = [](std::string& text, std::string const& piece) {
            size_t found = 0;
            while ((found = text.find(piece, found)) != std::string::npos) {
                text.erase(found, piece.size());
            }
        };

        std::string output;
        bool lastWasBlank = true;
        for (auto& line : lines) {
            trim(line);
            if (line.rfind("```", 0) == 0 || line.rfind("---", 0) == 0 || line.rfind("***", 0) == 0) {
                continue;
            }
            size_t hashes = 0;
            while (hashes < line.size() && line[hashes] == '#') {
                ++hashes;
            }
            if (hashes > 0) {
                line.erase(0, hashes);
                trim(line);
            }
            if (line.size() > 1 && (line[0] == '*' || line[0] == '+') && line[1] == ' ') {
                line[0] = '-';
            }
            for (size_t open = line.find('['); open != std::string::npos; open = line.find('[', open)) {
                size_t const middle = line.find("](", open);
                size_t const close = middle == std::string::npos ? std::string::npos : line.find(')', middle);
                if (close == std::string::npos) {
                    break;
                }
                line = line.substr(0, open) + line.substr(open + 1, middle - open - 1) + line.substr(close + 1);
            }
            for (size_t open = line.find('<'); open != std::string::npos; open = line.find('<', open)) {
                size_t const close = line.find('>', open);
                if (close == std::string::npos) {
                    break;
                }
                line.erase(open, close - open + 1);
            }
            eraseAll(line, "**");
            eraseAll(line, "__");
            eraseAll(line, "`");
            line.erase(std::remove(line.begin(), line.end(), '<'), line.end());
            line.erase(std::remove(line.begin(), line.end(), '>'), line.end());
            trim(line);

            if (line.empty()) {
                if (!lastWasBlank) {
                    output += '\n';
                }
                lastWasBlank = true;
                continue;
            }
            output += line;
            output += '\n';
            lastWasBlank = false;
        }
        trim(output);

        constexpr size_t MAX_NOTES_CHARS = 2400;
        if (output.size() > MAX_NOTES_CHARS) {
            size_t cut = output.rfind('\n', MAX_NOTES_CHARS);
            if (cut == std::string::npos || cut < MAX_NOTES_CHARS / 2) {
                cut = MAX_NOTES_CHARS;
            }
            output.erase(cut);
            trim(output);
            output += "\n...";
        }
        return output;
    }

    void followUpAfterUpdatePopup() {
        if (auto* menuScene = CCScene::get()) {
            menuScene->runAction(CCSequence::create(
                CCDelayTime::create(0.3f),
                CallFuncExt::create([] { showStartupNotice(); }),
                nullptr
            ));
        }
    }

    void skipUpdateVersion(std::string const& version) {
        Mod::get()->setSavedValue<std::string>(SKIPPED_UPDATE_KEY, version);
        (void)Mod::get()->saveData();
        say("update v{} skipped, you will be told when a newer one is out", version);
    }

    class UpdateAlertDelegate : public FLAlertLayerProtocol {
    public:
        void FLAlert_Clicked(FLAlertLayer*, bool isUpdate) override {
            if (isUpdate) {
                startUpdateDownload(pendingUpdateNotice.latestVersion);
            }
            followUpAfterUpdatePopup();
        }
    };

    UpdateAlertDelegate g_updateAlertDelegate;

    bool showUpdatePopup() {
        if (pendingUpdateNotice.isShown || pendingUpdateNotice.urlText.empty()) {
            return false;
        }
        auto* menuScene = CCScene::get();
        if (!menuScene || !childByType<MenuLayer>(menuScene)) {
            return false;
        }
        pendingUpdateNotice.isShown = true;

        bool const es = updateSpanish();
        std::string body = es
            ? fmt::format("tienes la v{}, la ultima es la {}.\n\nnovedades:\n", pendingUpdateNotice.installedVersion, pendingUpdateNotice.latestVersion)
            : fmt::format("v{} installed, latest is {}.\n\nwhat is new:\n", pendingUpdateNotice.installedVersion, pendingUpdateNotice.latestVersion);
        if (pendingUpdateNotice.notes.empty()) {
            body += es ? "esta version no trae notas." : "this release has no notes.";
        }
        else {
            body += pendingUpdateNotice.notes;
        }

        constexpr float POPUP_WIDTH = 440.f;
        auto* alert = FLAlertLayer::create(
            &g_updateAlertDelegate,
            es ? "after dav desactualizado" : "after dav out of date",
            body.c_str(),
            es ? "luego" : "later",
            es ? "actualizar" : "update",
            POPUP_WIDTH,
            true,
            280.f,
            1.f
        );
        if (!alert) {
            pendingUpdateNotice.isShown = false;
            return false;
        }

        if (alert->m_buttonMenu && alert->m_buttonMenu->getChildrenCount() >= 2) {
            std::vector<CCNode*> buttons;
            for (auto* child : CCArrayExt<CCNode*>(alert->m_buttonMenu->getChildren())) {
                buttons.push_back(child);
            }
            std::sort(buttons.begin(), buttons.end(), [](CCNode* a, CCNode* b) {
                return a->getPositionX() < b->getPositionX();
            });
            if (buttons.size() >= 2) {
                float const rowY = buttons[0]->getPositionY();
                buttons[0]->setPosition(CCPoint(-POPUP_WIDTH * 0.33f, rowY));
                buttons[1]->setPosition(CCPoint(POPUP_WIDTH * 0.33f, rowY));

                auto* caption = ButtonSprite::create(es ? "omitir" : "skip", 70, true, "bigFont.fnt", "GJ_button_04.png", 30.f, 0.8f);
                Ref<FLAlertLayer> alertRef = alert;
                auto skipVersion = pendingUpdateNotice.latestVersion;
                auto* skipButton = CCMenuItemExt::createSpriteExtra(caption, [alertRef, skipVersion](CCMenuItemSpriteExtra*) {
                    skipUpdateVersion(skipVersion);
                    Loader::get()->queueInMainThread([alertRef] {
                        alertRef->removeFromParentAndCleanup(true);
                        followUpAfterUpdatePopup();
                    });
                });
                skipButton->setPosition(CCPoint(0.f, rowY));
                alert->m_buttonMenu->addChild(skipButton);
            }
        }
        alert->show();
        return true;
    }

    void announceUpdate(bool isLoud, std::string const& installedVersion, std::string const& latestVersion, std::string const& notes) {
        if (Mod::get()->getSavedValue<std::string>(SKIPPED_UPDATE_KEY, "") == latestVersion) {
            say("update {} is available but you skipped it", latestVersion);
            return;
        }
        auto updateUrlText = fmt::format("{}{}", RELEASE_URL_PREFIX, latestVersion);
        say("out of date: v{} installed, latest is {}", installedVersion, latestVersion);
        say("update at {}", updateUrlText);
        log::warn("after dav is out of date: v{} installed, latest is {}", installedVersion, latestVersion);
        log::warn("update at {}", updateUrlText);

        pendingUpdateNotice.installedVersion = installedVersion;
        pendingUpdateNotice.latestVersion = latestVersion;
        pendingUpdateNotice.urlText = updateUrlText;
        pendingUpdateNotice.notes = cleanReleaseNotes(notes);
        showUpdatePopup();
    }

    constexpr bool UPDATES_ENABLED = true;

    void checkForUpdates(bool isLoud) {
        if (!UPDATES_ENABLED) {
            return;
        }
        if (!updateChecksEnabled()) {
            static bool hasSaidOff = false;
            if (!hasSaidOff) {
                hasSaidOff = true;
                say("update check is off (mod settings -> check for updates)");
            }
            return;
        }
        static bool hasChecked = false;
        static auto lastCheckTime = std::chrono::steady_clock::now() - std::chrono::minutes(11);
        auto currentTime = std::chrono::steady_clock::now();
        if (hasChecked && currentTime - lastCheckTime < std::chrono::minutes(10)) {
            return;
        }
        hasChecked = true;
        lastCheckTime = currentTime;

        auto installedVersion = cleanVersion(Mod::get()->getVersion().toVString());
        async::spawn(
            web::WebRequest()
                .header("Accept", "application/vnd.github+json")
                .userAgent("Afterflow-Updater")
                .get(LATEST_RELEASE_API_URL),
            [isLoud, installedVersion](web::WebResponse webResponse) {
                if (!webResponse.ok()) {
                    if (isLoud) {
                        say("update check failed: http {} (v{})", webResponse.code(), installedVersion);
                        log::warn("after dav update check failed: http {}", webResponse.code());
                    }
                    return;
                }

                auto json = webResponse.json();
                if (!json.isOk()) {
                    if (isLoud) {
                        say("version check failed: bad response");
                    }
                    return;
                }

                auto tag = json.unwrap()["tag_name"].asString();
                if (!tag.isOk()) {
                    if (isLoud) {
                        say("version check failed: release has no tag");
                    }
                    return;
                }

                auto latestVersion = cleanVersion(tag.unwrap());
                if (latestVersion.empty()) {
                    return;
                }

                std::string notes;
                auto body = json.unwrap()["body"].asString();
                if (body.isOk()) {
                    notes = body.unwrap();
                }

                if (!isNewerVersion(latestVersion, installedVersion)) {
                    if (isLoud) {
                        say("version check: up to date (v{})", installedVersion);
                    }
                    return;
                }

                geode::queueInMainThread([isLoud, installedVersion, latestVersion, notes] {
                    announceUpdate(isLoud, installedVersion, latestVersion, notes);
                });
            }
        );
    }

#ifdef _WIN32

    std::filesystem::path windowsPowerShellExecutablePath() {
        wchar_t systemDirectory[MAX_PATH] = {};
        UINT systemDirectoryLength = GetSystemDirectoryW(systemDirectory, MAX_PATH);
        if (systemDirectoryLength > 0 && systemDirectoryLength < MAX_PATH) {
            auto powerShellPath = std::filesystem::path(systemDirectory) / "WindowsPowerShell" / "v1.0" / "powershell.exe";
            std::error_code errorCode;
            if (std::filesystem::exists(powerShellPath, errorCode)) {
                return powerShellPath;
            }
        }

        for (auto const* executableName : { L"powershell.exe", L"pwsh.exe" }) {
            wchar_t foundPath[MAX_PATH] = {};
            DWORD foundLength = SearchPathW(nullptr, executableName, nullptr, MAX_PATH, foundPath, nullptr);
            if (foundLength > 0 && foundLength < MAX_PATH) {
                return std::filesystem::path(foundPath);
            }
        }

        return {};
    }

    void bringWindowsTerminalToFront(HWND terminalWindow) {
        if (!terminalWindow) {
            return;
        }
        if (IsIconic(terminalWindow)) {
            ShowWindow(terminalWindow, SW_RESTORE);
        }
        else {
            ShowWindow(terminalWindow, SW_SHOW);
        }
        SetWindowPos(
            terminalWindow,
            HWND_TOPMOST,
            0,
            0,
            0,
            0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW
        );
        SetForegroundWindow(terminalWindow);
    }

    void focusWindowsTerminalWhenReady(DWORD processId) {
        std::thread([processId] {
            for (int attempt = 0; attempt < 50; ++attempt) {
                Sleep(100);
                HWND terminalWindow = FindWindowW(nullptr, L"After Dav");
                if (!terminalWindow) {
                    continue;
                }
                DWORD windowProcessId = 0;
                GetWindowThreadProcessId(terminalWindow, &windowProcessId);
                if (windowProcessId == processId) {
                    bringWindowsTerminalToFront(terminalWindow);
                    return;
                }
            }
        }).detach();
    }

    void monitorWindowsTerminalProcess(DWORD processId) {
        std::thread([processId] {
            HANDLE processHandle = OpenProcess(
                SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId
            );
            if (!processHandle) {
                return;
            }
            DWORD waitResult = WaitForSingleObject(processHandle, 5000);
            CloseHandle(processHandle);
            if (waitResult != WAIT_OBJECT_0) {
                return;
            }

            std::ifstream errorFile(windowsTerminalErrorPath());
            std::string errorLine;
            if (!std::getline(errorFile, errorLine) || errorLine.empty()) {
                return;
            }
            log::warn("terminal process exited: {}", errorLine);
            geode::queueInMainThread([errorLine] {
                say("terminal failed to open: {}", errorLine);
            });
        }).detach();
    }

    bool launchWindowsTerminal() {
        writeWindowsTerminalPowerShell();

        auto powerShellPath = windowsPowerShellExecutablePath();
        if (powerShellPath.empty()) {
            log::warn("could not find powershell.exe or pwsh.exe");
            return false;
        }

        auto scriptPath = windowsTerminalPowerShellPath();
        std::error_code errorCode;
        if (!std::filesystem::exists(scriptPath, errorCode)) {
            log::warn("terminal script was not created: {}", scriptPath.string());
            return false;
        }

        auto commandLine = L"\"" + powerShellPath.wstring()
            + L"\" -NoLogo -NoProfile -STA -ExecutionPolicy Bypass -File \""
            + scriptPath.wstring() + L"\"";
        auto workingDirectory = scriptPath.parent_path().wstring();

        STARTUPINFOW startupInfo = {};
        startupInfo.cb = sizeof(startupInfo);
        PROCESS_INFORMATION processInfo = {};
        BOOL created = CreateProcessW(
            powerShellPath.c_str(),
            commandLine.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
            &startupInfo,
            &processInfo
        );
        if (!created) {
            log::warn("could not start powershell terminal (error {})", GetLastError());
            return false;
        }

        {
            std::ofstream pidFile(windowsTerminalPidPath(), std::ios::trunc);
            if (pidFile) {
                pidFile << processInfo.dwProcessId;
            }
        }

        log::info("started terminal process {}", processInfo.dwProcessId);
        focusWindowsTerminalWhenReady(processInfo.dwProcessId);
        monitorWindowsTerminalProcess(processInfo.dwProcessId);
        CloseHandle(processInfo.hThread);
        CloseHandle(processInfo.hProcess);
        return true;
    }

    bool launchWindowsTerminalWithWScript() {
        writeWindowsTerminalScript();

        auto scriptPath = windowsTerminalScriptPath();
        std::error_code errorCode;
        if (!std::filesystem::exists(scriptPath, errorCode)) {
            log::warn("terminal launcher was not created: {}", scriptPath.string());
            return false;
        }

        auto workingDirectory = scriptPath.parent_path().wstring();
        auto parameters = L"\"" + scriptPath.wstring() + L"\"";
        auto shellResult = ShellExecuteW(
            nullptr,
            L"open",
            L"wscript.exe",
            parameters.c_str(),
            workingDirectory.empty() ? nullptr : workingDirectory.c_str(),
            SW_HIDE
        );
        auto shellResultCode = reinterpret_cast<INT_PTR>(shellResult);
        if (shellResultCode <= 32) {
            log::warn("could not open terminal launcher (shell execute returned {})", shellResultCode);
            return false;
        }
        return true;
    }

    bool windowsTerminalRunning() {
        std::ifstream inputFile(windowsTerminalPidPath());
        unsigned long processId = 0;
        if (!(inputFile >> processId) || processId == 0) {
            return false;
        }

        HANDLE processHandle = OpenProcess(
            PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, static_cast<DWORD>(processId)
        );
        if (!processHandle) {
            std::error_code processErrorCode;
            std::filesystem::remove(windowsTerminalPidPath(), processErrorCode);
            return false;
        }

        DWORD waitResult = WaitForSingleObject(processHandle, 0);
        wchar_t imagePath[MAX_PATH] = {};
        DWORD imagePathLength = MAX_PATH;
        bool hasImagePath = QueryFullProcessImageNameW(processHandle, 0, imagePath, &imagePathLength) != 0;
        CloseHandle(processHandle);

        std::wstring processName(imagePath, hasImagePath ? imagePathLength : 0);
        for (auto& character : processName) {
            character = static_cast<wchar_t>(std::towlower(character));
        }
        bool isPowerShellProcess = processName.find(L"powershell.exe") != std::wstring::npos
            || processName.find(L"pwsh.exe") != std::wstring::npos;
        if (waitResult == WAIT_TIMEOUT && isPowerShellProcess) {
            return true;
        }

        std::error_code cleanupErrorCode;
        std::filesystem::remove(windowsTerminalPidPath(), cleanupErrorCode);
        return false;
    }
#endif

#ifdef GEODE_IS_MACOS
    bool macTerminalRunning() {
        std::ifstream inputFile(macTerminalPidPath());
        long processId = 0;
        if (!(inputFile >> processId) || processId <= 0) {
            return false;
        }
        if (kill(static_cast<pid_t>(processId), 0) == 0) {
            return true;
        }

        std::error_code errorCode;
        std::filesystem::remove(macTerminalPidPath(), errorCode);
        return false;
    }
#endif

    void closeTerminal() {
        if (isMobileHost()) {
            return;
        }
        if (hostOS() == HostOS::Linux) {
            ensureWineRuntimeDir();
            auto closePath = wineRuntimeDir() / "close";
            std::ofstream closeFile(closePath, std::ios::trunc);
            if (closeFile) {
                closeFile << "close\n";
            }
            else {
                log::warn("could not write terminal close trigger {}", closePath.string());
            }

            std::error_code errorCode;
            std::filesystem::remove(wineRuntimeDir() / "open-kitty", errorCode);
            return;
        }

        if (hostOS() == HostOS::Mac) {
#ifdef GEODE_IS_MACOS
            if (!macTerminalRunning()) {
                return;
            }
            std::ofstream closeFile(macTerminalClosePath(), std::ios::trunc);
            if (closeFile) {
                closeFile << "close\n";
            }
            else {
                log::warn("could not write terminal close trigger");
            }
#endif
            return;
        }

#ifdef _WIN32
        if (windowsTerminalRunning()) {
            std::ofstream closeFile(windowsTerminalClosePath(), std::ios::trunc);
            if (closeFile) {
                closeFile << "close\n";
            }
            else {
                log::warn("could not write terminal close trigger");
            }
        }

        if (HWND terminalWindow = FindWindowW(nullptr, L"After Dav")) {
            PostMessageW(terminalWindow, WM_CLOSE, 0, 0);
        }
#endif
    }

    void toggleTerminal() {
        if (!isTerminalEnabled()) {
            log::info("terminal toggle ignored (disabled)");
            return;
        }

        std::error_code errorCode;
        if (!std::filesystem::exists(terminalScriptPath(), errorCode)) {
            writeTerminalScript();
        }

        if (hostOS() == HostOS::Linux) {
            ensureWineRuntimeDir();
            std::error_code cleanupErrorCode;
            std::filesystem::remove(wineRuntimeDir() / "close", cleanupErrorCode);

            auto openTriggerPath = wineRuntimeDir() / "open-kitty";
            std::ofstream triggerFile(openTriggerPath, std::ios::trunc);
            if (triggerFile) {
                triggerFile << "toggle\n";
                log::info("wrote kitty trigger {}", openTriggerPath.string());
            }
            else {
                log::warn("could not write kitty trigger {}", openTriggerPath.string());
            }
            return;
        }

        if (hostOS() == HostOS::Mac) {
#ifdef GEODE_IS_MACOS
            ensureMacRuntimeDir();
            if (macTerminalRunning()) {
                std::ofstream closeFile(macTerminalClosePath(), std::ios::trunc);
                if (closeFile) {
                    closeFile << "close\n";
                }
                else {
                    log::warn("could not write terminal close trigger");
                }
                return;
            }

            auto command = "/usr/bin/open -a Terminal " + shellQuote(terminalScriptPath().string());
            int openResult = std::system(command.c_str());
            if (openResult != 0) {
                log::warn("could not open terminal launcher (open returned {})", openResult);
            }
#else
            log::warn("mac terminal is only available on macos");
#endif
            return;
        }

#ifdef _WIN32
        if (HWND terminalWindow = FindWindowW(nullptr, L"After Dav")) {
            if (GetForegroundWindow() != terminalWindow) {
                bringWindowsTerminalToFront(terminalWindow);
                return;
            }
            closeTerminal();
            return;
        }

        if (windowsTerminalRunning()) {
            closeTerminal();
            return;
        }

        if (!launchWindowsTerminal() && !launchWindowsTerminalWithWScript()) {
            say("terminal failed to open");
        }
#else
        log::warn("terminal is not available on this platform");
#endif
    }

    bool isGhost(PlayerObject* playerObject) {
        return playerObject && (playerObject == state.ghostPlayer1 || playerObject == state.ghostPlayer2);
    }

    void resetPending() {
        state.queuedInputs.clear();
        state.inputShiftTicks = 0;
        state.releaseShiftTicks = 0;
    }

    void readSettings() {
        state.smartEnabled = true;
        state.budgetMilliseconds = 6.0;
        state.automaticBudget = false;
        state.practiceModeOnly = false;
        state.groundHorizonTicks = 130;
        state.waveHorizonTicks = 65;
        state.assumeOrbHits = true;
        state.orbClickEnabled = true;
        state.tryBothOrbCandidates = true;
        state.avoidMovingObjects = false;
        state.autoReleaseEnabled = false;
        state.autoReleaseWindowTicks = 6;
        state.driftCheckEnabled = false;
        state.spamGapTicks = 16;
        state.orbAlignEnabled = true;
        state.orbTimingEnabled = true;
        state.orbAlignToGround = false;
        state.fullSimulationState = true;
        state.learningEnabled = false;
        state.robotSmartEnabled = true;
        state.spiderSmartEnabled = true;
        state.ufoSmartEnabled = true;
        state.ballSmartEnabled = true;
        state.swingSmartEnabled = true;
        state.trainingMode = false;
        state.perLevelStats = false;
        state.heatmapEnabled = false;
        state.moreTimeEnabled = false;
        state.dashAutoReleaseEnabled = false;
        state.performanceLogEnabled = false;
        state.shipBufferEnabled = true;
        state.lateCrashTicks = 90;
        state.robustSaveMode = false;
        state.ignoreTouchingObjects = true;
        state.deathLogEnabled = false;
        state.explainEnabled = false;
        state.lowLatencyMode = false;
        state.predictMovingObjects = false;
        state.shipMaxDelayTicks = 4;
        state.shipSpamGapTicks = 6;
        state.clickBetweenFramesSync = true;
        state.robotAutoReleaseEnabled = false;
        state.autoNormalRunsEnabled = false;
        state.waveVersion46Mode = false;
        state.waveMarginEnabled = true;
        state.orbWindowTicks = 6;
        state.performanceMode = false;
        state.userBudgetMilliseconds = 6.0;
        state.wasAutoReleased = false;
        state.consoleEnabled = false;
        state.showPathEnabled = false;
    }

    int advantageDisplayTicks();

    double budgetCeiling() {
        auto* cocosDirector = CCDirector::get();
        double frameMilliseconds = cocosDirector ? cocosDirector->getAnimationInterval() * 1000.0 : 16.6;
        if (!(frameMilliseconds > 1.0 && frameMilliseconds < 100.0)) {
            frameMilliseconds = 16.6;
        }
        auto const& advantage = advantageAt(g_advantageTicks);
        double ceiling = std::clamp(frameMilliseconds * 0.4, 3.0, 7.0) * advantage.budgetScale;
        if (g_advantageTicks > SEARCH_SCALE_START_TICKS) {
            ceiling = std::min(ceiling, std::max(frameMilliseconds * advantage.frameCap, advantage.floorCapMs));
        }
        if (potatoMode()) {
            ceiling = std::min(ceiling, POTATO_CEILING_MS);
        }
        return ceiling;
    }

    void clickBudget() {
        double budgetScale = std::clamp(static_cast<double>(stepScale()), 1.0, 1.5);
        double budgetMilliseconds = state.userBudgetMilliseconds * budgetScale;
        if (auto* cocosDirector = CCDirector::get()) {
            double frameInterval = cocosDirector->getAnimationInterval() * 1000.0;
            double frameDuration = cocosDirector->getDeltaTime() * 1000.0;
            if (frameInterval > 0.0 && frameDuration > frameInterval * 1.5 && advantageDisplayTicks() <= SEARCH_SCALE_START_TICKS) {
                budgetMilliseconds = std::min(budgetMilliseconds, 3.0);
            }
        }
        if (potatoMode()) {
            budgetMilliseconds = std::min(budgetMilliseconds, POTATO_BUDGET_MS);
        }
        if (perfProtectionOn() && frameGuard.scale < 1.0) {
            double guardScale = frameGuard.scale;
            int const window = advantageDisplayTicks();
            if (window > SEARCH_SCALE_START_TICKS) {
                double const reach = std::clamp(static_cast<double>(window - SEARCH_SCALE_START_TICKS) / static_cast<double>(CUSTOM_TICKS_MAX - SEARCH_SCALE_START_TICKS), 0.0, 1.0);
                guardScale = std::max(guardScale, 0.45 + 0.5 * reach);
            }
            budgetMilliseconds = std::max(budgetMilliseconds * guardScale, GUARD_MIN_BUDGET_MS);
        }
        state.budgetMilliseconds = std::min(budgetMilliseconds, budgetCeiling());
    }

    void applyStage() {
        if (state.stageIndex >= 0 && state.stageIndex < STAGE_TABLE_SIZE) {
            auto const& stageDefinition = STAGE_TABLE[state.stageIndex];
            state.isEnabled = stageDefinition.isEnabled;
            state.ticksAllModes = stageDefinition.ticksAllModes;
            state.ticksWaveMode = stageDefinition.ticksWaveMode;
        } else if (auto* custom = customStageFor(state.stageIndex)) {
            state.isEnabled = true;
            state.ticksAllModes = custom->ticksAll;
            state.ticksWaveMode = custom->ticksWave;
        } else {
            state.isEnabled = true;
            state.ticksAllModes = 2;
            state.ticksWaveMode = 2;
        }
    }

    void loadOrbBuffer() {
        state.orbBufferEnabled = Mod::get()->getSavedValue<bool>("orb-buffer-on", false);
        state.orbBufferTicks = std::clamp(Mod::get()->getSavedValue<int>("orb-buffer-ticks", ORB_BUFFER_DEFAULT), 0, ORB_BUFFER_MAX);
    }

    void saveOrbBuffer() {
        Mod::get()->setSavedValue<bool>("orb-buffer-on", state.orbBufferEnabled);
        Mod::get()->setSavedValue<int>("orb-buffer-ticks", state.orbBufferTicks);
        (void)Mod::get()->saveData();
    }

    void setOrbBufferTicks(int value) {
        state.orbBufferTicks = std::clamp(value, 0, ORB_BUFFER_MAX);
        saveOrbBuffer();
        rearmAssist();
    }

    void setOrbBufferEnabled(bool enabled) {
        if (state.orbBufferEnabled == enabled) {
            return;
        }
        state.orbBufferEnabled = enabled;
        resetPending();
        rearmAssist();
        saveOrbBuffer();
        say("orb buffer {} ({}t)", enabled ? "on" : "off", state.orbBufferTicks);
        if (enabled && !Mod::get()->getSavedValue<bool>(ORB_WARNING_HIDDEN, false)) {
            Loader::get()->queueInMainThread([] { showOrbBufferWarning(false); });
        }
    }

    std::string stageText() {
        if (!state.isEnabled) {
            return "off (raw input)";
        }
        return fmt::format("{}t all / {}t wave", state.ticksAllModes, state.ticksWaveMode);
    }

    std::string stageBanner() {
        if (!state.isEnabled) {
            return "stage off (100% raw input)";
        }
        return fmt::format("stage {}: {} ticks all | {} ticks wave ({:g}f all | {:g}f wave @ 60fps)",
            state.stageIndex + 1, state.ticksAllModes, state.ticksWaveMode, state.ticksAllModes / 4.f, state.ticksWaveMode / 4.f);
    }


    SpamConfig g_spamCfg;
    dvspam::Meter g_spamMeter;
    dvspam::Pulse g_spamPulse;
    dvspam::Hover g_spamHover;
    dvspam::Slope g_spamSlope;
    bool g_spamActive = false;
    bool g_spamDown = false;
    bool g_spamSending = false;
    bool g_spamUserHeld = false;
    bool g_spamUserFirst = true;
    double g_spamCps = 0.0;
    double g_spamSince = 0.0;
    double g_spamStopped = -1e9;
    int g_spamClicks = 0;
    int g_spamLastMode = -1;

    double spamNow() {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    double g_spamCfgStamp = -1e9;

    SpamMode spamModeOf(PlayerObject* player) {
        if (player->m_isShip) return SM_SHIP;
        if (player->m_isBall) return SM_BALL;
        if (player->m_isBird) return SM_UFO;
        if (player->m_isDart) return SM_WAVE;
        if (player->m_isRobot) return SM_ROBOT;
        if (player->m_isSpider) return SM_SPIDER;
        if (player->m_isSwing) return SM_SWING;
        return SM_CUBE;
    }

    bool spamIsFlying(SpamMode mode) {
        return mode == SM_SHIP || mode == SM_WAVE || mode == SM_UFO || mode == SM_SWING;
    }

    std::string spamKey(char const* prefix, SpamMode mode) {
        return std::string(prefix) + SPAM_MODE_KEYS[mode];
    }

    void spamReadSettings() {
        auto* mod = Mod::get();
        auto& cfg = g_spamCfg;
        cfg.enabled = mod->getSettingValue<bool>("spam-enabled");
        cfg.quick = mod->getSettingValue<bool>("spam-quick-start");
        cfg.straight = mod->getSettingValue<bool>("spam-go-straight");
        cfg.match = mod->getSettingValue<bool>("spam-match-speed");
        cfg.ufoStraight = mod->getSettingValue<bool>("spam-ufo-straight");
        cfg.trigger = static_cast<double>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("spam-trigger-cps"), SPAM_TRIGGER_MIN, SPAM_TRIGGER_MAX));
        cfg.hold = std::clamp<int64_t>(mod->getSettingValue<int64_t>("spam-hold-percent"), 10, 90) / 100.0;
        auto path = mod->getSettingValue<std::string>("spam-wave-path");
        cfg.path = path == "up" ? 1 : (path == "down" ? -1 : 0);
        cfg.angle = static_cast<double>(std::clamp<int64_t>(mod->getSettingValue<int64_t>("spam-wave-angle"), 5, 35));
        for (int mode = 0; mode < SM_COUNT; ++mode) {
            cfg.on[mode] = mod->getSettingValue<bool>(spamKey("spam-mode-", static_cast<SpamMode>(mode)));
            cfg.cps[mode] = static_cast<double>(std::clamp<int64_t>(
                mod->getSettingValue<int64_t>(spamKey("spam-cps-", static_cast<SpamMode>(mode))), SPAM_CPS_MIN, SPAM_CPS_MAX));
        }
    }

    void spamRefreshSettings() {
        double const now = spamNow();
        if (now - g_spamCfgStamp < 0.5) {
            return;
        }
        g_spamCfgStamp = now;
        spamReadSettings();
    }

    void spamSend(GJBaseGameLayer* layer, bool down) {
        g_spamDown = down;
        state.hasAppliedInput = down;
        g_spamClicks += down ? 1 : 0;
        g_spamSending = true;
        layer->handleButton(down, 1, g_spamUserFirst);
        g_spamSending = false;
    }

    void spamStop(GJBaseGameLayer* layer, char const* why) {
        if (!g_spamActive) {
            return;
        }
        g_spamActive = false;
        g_spamStopped = spamNow();
        appendTerminalLog(fmt::format("spam assist: handed back{} after {:.1f}s, {} clicks", why, spamNow() - g_spamSince, g_spamClicks));
        if (g_spamDown != g_spamUserHeld) {
            spamSend(layer, g_spamUserHeld);
        }
        state.hasAppliedInput = g_spamUserHeld;
    }

    double spamCpsFor(SpamMode mode) {
        return g_spamCfg.match ? std::clamp(g_spamMeter.rate(5), static_cast<double>(SPAM_CPS_MIN), static_cast<double>(SPAM_CPS_MAX)) : g_spamCfg.cps[mode];
    }

    int spamTiltOf(SpamMode mode) {
        return mode == SM_WAVE ? g_spamCfg.path : 0;
    }

    int spamStepOnce(PlayerObject* player, unsigned tick) {
        SpamMode const mode = spamModeOf(player);
        double const up = player->m_isUpsideDown ? -1.0 : 1.0;
        double const x = player->getPositionX();
        double const y = player->getPositionY();
        double const period = dvspam::TICKS_PER_SECOND / g_spamCps;
        if (int tilt = spamTiltOf(mode)) {
            g_spamSlope.observe(x, y);
            g_spamPulse.syncHeld(g_spamDown, tick);
            double const slope = tilt * std::tan(g_spamCfg.angle * 3.14159265358979323846 / 180.0);
            return g_spamPulse.step(tick, g_spamCps, g_spamSlope.hold(slope, up));
        }
        bool const levels = g_spamCfg.straight && spamIsFlying(mode) && (mode != SM_UFO || g_spamCfg.ufoStraight);
        if (levels) {
            g_spamHover.held = g_spamDown;
            int const half = std::max(1, static_cast<int>(std::lround(period / 2.0)));
            int const gap = std::max(2, static_cast<int>(std::lround(period)));
            switch (mode) {
                case SM_SHIP: return g_spamHover.hold(y, up, 10.0, half);
                case SM_WAVE: return g_spamHover.hold(y, up, 1.0, half);
                case SM_UFO: return g_spamHover.tap(y, up, 12.0, gap);
                default: return g_spamHover.swing(y, player->m_isUpsideDown, 1.5, std::max(2, gap / 2));
            }
        }
        g_spamPulse.syncHeld(g_spamDown, tick);
        return g_spamPulse.step(tick, g_spamCps, g_spamCfg.hold);
    }

    bool spamTakeOver(GJBaseGameLayer* layer, PlayLayer* playLayer, bool down, bool first) {
        g_spamUserHeld = down;
        g_spamUserFirst = first;
        if (!down) {
            g_spamMeter.release(spamNow());
            return g_spamActive;
        }
        spamRefreshSettings();
        double const now = spamNow();
        g_spamMeter.press(now);
        int const needed = (g_spamCfg.quick || now - g_spamStopped < 0.4) ? 2 : 3;
        SpamMode const mode = spamModeOf(playLayer->m_player1);
        if (g_spamActive) {
            return true;
        }
        if (!g_spamCfg.enabled || !g_spamCfg.on[mode] || !g_spamMeter.spamming(g_spamCfg.trigger, needed)) {
            return false;
        }
        unsigned const tick = static_cast<unsigned>(currentTick);
        g_spamActive = true;
        g_spamCps = spamCpsFor(mode);
        g_spamPulse.start(tick);
        g_spamHover.start(playLayer->m_player1->getPositionY());
        g_spamSlope.start(playLayer->m_player1->getPositionX(), playLayer->m_player1->getPositionY());
        g_spamSince = now;
        g_spamClicks = 0;
        g_spamLastMode = mode;
        resetPending();
        int const first_action = spamStepOnce(playLayer->m_player1, tick);
        g_spamHover.held = true;
        g_spamHover.dwell = 0;
        spamSend(layer, true);
        (void)first_action;
        appendTerminalLog(fmt::format("spam assist: took over at {:.0f} cps ({})", g_spamMeter.rate(needed), SPAM_MODE_KEYS[mode]));
        return true;
    }

    void spamTick(PlayLayer* playLayer, PlayerObject* player, unsigned tick) {
        SpamMode const mode = spamModeOf(player);
        if (!g_spamCfg.enabled) {
            spamStop(playLayer, ", switched off");
        }
        else if (!g_spamCfg.on[mode]) {
            spamStop(playLayer, ", mode off");
        }
        else if (!g_spamMeter.alive(spamNow(), g_spamCfg.trigger)) {
            spamStop(playLayer, "");
        }
        else {
            g_spamCps = spamCpsFor(mode);
            if (static_cast<int>(mode) != g_spamLastMode) {
                g_spamLastMode = mode;
                g_spamHover.start(player->getPositionY());
            }
            if (int action = spamStepOnce(player, tick)) {
                spamSend(playLayer, action > 0);
            }
        }
    }

    void spamReset() {
        g_spamActive = false;
        g_spamDown = false;
        g_spamPulse.held = false;
        g_spamMeter.reset();
    }

    struct SpamView {
        bool active = false;
        double cps = 0.0;
        double yourCps = 0.0;
        char const* mode = "";
        bool inLevel = false;
    };

    SpamView spamView() {
        SpamView view;
        view.active = g_spamActive;
        view.cps = g_spamCps;
        view.yourCps = g_spamMeter.alive(spamNow(), 1.0) ? g_spamMeter.rate(5) : 0.0;
        if (auto* playLayer = PlayLayer::get()) {
            view.inLevel = true;
            view.mode = SPAM_MODE_KEYS[spamModeOf(playLayer->m_player1)];
        }
        return view;
    }

    void spamToggle() {
        bool const next = !Mod::get()->getSettingValue<bool>("spam-enabled");
        Mod::get()->setSettingValue<bool>("spam-enabled", next);
        g_spamCfg.enabled = next;
        appendTerminalLog(next ? "spam assist on" : "spam assist off");
    }

    int spamIntSetting(char const* key) {
        return static_cast<int>(Mod::get()->getSettingValue<int64_t>(key));
    }

    constexpr float SIDEBAR_WIDTH = 156.f;
    constexpr float DECK_WIDTH = 860.f + SIDEBAR_WIDTH;
    constexpr float DECK_HEIGHT = 460.f;
    constexpr float DECK_RADIUS = 17.f;
    constexpr float MARGIN = 24.f;
    constexpr float CONTENT_X = MARGIN + SIDEBAR_WIDTH;
    constexpr float CONTENT_WIDTH = DECK_WIDTH - MARGIN * 2.f - SIDEBAR_WIDTH;
    constexpr float CONTENT_RIGHT = CONTENT_X + CONTENT_WIDTH;

    constexpr float HEADER_Y = 428.f;
    constexpr float STATUS_HEIGHT = 28.f;

    constexpr int TAB_COUNT = 6;
    constexpr float SIDEBAR_CARD_W = SIDEBAR_WIDTH - 12.f;
    constexpr float SIDEBAR_CARD_TOP = 404.f;
    constexpr float TAB_ITEM_X = MARGIN + 6.f;
    constexpr float TAB_ITEM_W = SIDEBAR_CARD_W - 12.f;
    constexpr float TAB_ITEM_H = 38.f;
    constexpr float TAB_PITCH = 44.f;
    constexpr float TAB_TOP = SIDEBAR_CARD_TOP - 12.f;
    constexpr float TAB_LABEL_SCALE = 0.5f;
    constexpr float TAB_DRAG_SLOP = 9.f;
    constexpr float TAB_IND_WIDTH = 104.f;

    constexpr float CARD_TOP = 350.f;
    constexpr float CARD_BOTTOM = 76.f;
    constexpr float CARD_HEIGHT = CARD_TOP - CARD_BOTTOM;
    constexpr float CARD_RADIUS = 13.f;

    constexpr float LOG_X = CONTENT_X;
    constexpr float LOG_Y = CARD_BOTTOM;
    constexpr float LOG_WIDTH = CONTENT_WIDTH;
    constexpr float LOG_HEIGHT = CARD_HEIGHT;
    constexpr float LOG_HEADER_Y = 320.f;
    constexpr float SETTINGS_HEADER_Y = 330.f;
    constexpr float PAGE_TITLE_SCALE = 0.18f;
    constexpr float LOG_DIVIDER_Y = 302.f;
    constexpr float LOG_LINE_START_Y = 282.f;
    constexpr float LOG_LINE_STEP = 44.f;
    constexpr int LOG_LINE_COUNT = 5;

    constexpr float STAGE_NAME_Y = 300.f;
    constexpr float STAGE_META_Y = 274.f;

    constexpr float STAGE_TRACK_X = CONTENT_X + 20.f;
    constexpr float STAGE_TRACK_Y = 212.f;
    constexpr float STAGE_TRACK_WIDTH = CONTENT_WIDTH - 40.f;
    constexpr float STAGE_TRACK_HEIGHT = 36.f;
    constexpr float STAGE_TRACK_PADDING = 4.f;
    constexpr float STAGE_TRACK_GAP = 3.f;
    float stageSlotWidth() {
        int count = stageTotalCount();
        if (count < 1) { count = 1; }
        return (STAGE_TRACK_WIDTH - STAGE_TRACK_PADDING * 2.f
            - STAGE_TRACK_GAP * static_cast<float>(count - 1)) / static_cast<float>(count);
    }
    constexpr float STAGE_CELL_HEIGHT = 28.f;
    constexpr float STAGE_LABEL_Y = STAGE_TRACK_Y + STAGE_TRACK_HEIGHT * 0.5f;

    constexpr float STAGE_TIMING_ALL_Y = 184.f;
    constexpr float STAGE_TIMING_WAVE_Y = 150.f;
    constexpr float STAGE_TIMING_ORB_Y = 112.f;
    constexpr float STAGE_HINT_Y = 83.f;
    constexpr float STAGE_BAR_X = CONTENT_X + 406.f;
    constexpr float STAGE_BAR_WIDTH = CONTENT_RIGHT - 22.f - STAGE_BAR_X;

    constexpr float TICK_BTN_W = 42.f;
    constexpr float TICK_BTN_H = 30.f;
    constexpr float TICK_BTN_X[4] = { CONTENT_X + 122.f, CONTENT_X + 168.f, CONTENT_X + 300.f, CONTENT_X + 346.f };
    constexpr float TICK_VALUE_X = CONTENT_X + 214.f;
    constexpr float TICK_VALUE_W = 80.f;
    constexpr float TICK_LABEL_MAX_WIDTH = 92.f;
    constexpr float ADVANTAGE_LABEL_WIDTH = 150.f;
    constexpr double ADVANTAGE_TICKS_PER_SECOND = 240.0;

    int advantageDisplayTicks() {
        int best = 0;
        if (state.isEnabled) {
            best = std::max(state.ticksAllModes, state.ticksWaveMode);
        }
        if (state.orbBufferEnabled) {
            best = std::max(best, state.orbBufferTicks);
        }
        for (int mode = 0; mode < MODE_TICK_COUNT; ++mode) {
            best = std::max(best, modeTicksAt(mode));
        }
        return std::clamp(best, 0, CUSTOM_TICKS_MAX);
    }

    constexpr float COPY_X = CONTENT_RIGHT - 20.f - 74.f;
    constexpr float COPY_Y = SETTINGS_HEADER_Y - 16.f;
    constexpr float COPY_WIDTH = 74.f;
    constexpr float COPY_HEIGHT = 32.f;

    constexpr float LOG_EXPAND_WIDTH = 86.f;
    constexpr float LOG_EXPAND_X = COPY_X - 10.f - LOG_EXPAND_WIDTH;
    constexpr float LOG_EXPAND_HEIGHT = COPY_HEIGHT;
    constexpr float SAFE_MODE_WIDTH = 150.f;
    constexpr float SAFE_MODE_HEIGHT = 42.f;
    constexpr float SAFE_MODE_X = LOG_EXPAND_X - 10.f - SAFE_MODE_WIDTH;
    constexpr float LOG_PANE_TOP = LOG_DIVIDER_Y - 8.f;
    constexpr float LOG_PANE_BOTTOM = CARD_BOTTOM + 6.f;

    constexpr int LOG_VIEW_LINE_COUNT = 12;
    constexpr float LOG_VIEW_LINE_STEP = 29.f;
    constexpr float LOG_VIEW_LINE_SCALE = 0.62f;
    constexpr float LOG_VIEW_CARD_X = 14.f;
    constexpr float LOG_VIEW_CARD_Y = 14.f;
    constexpr float LOG_VIEW_CARD_WIDTH = DECK_WIDTH - 28.f;
    constexpr float LOG_VIEW_CARD_HEIGHT = DECK_HEIGHT - 28.f;

    constexpr float DISMISS_X = CONTENT_RIGHT - 34.f;
    constexpr float DISMISS_Y = HEADER_Y - 17.f;
    constexpr float DISMISS_WIDTH = 34.f;
    constexpr float DISMISS_HEIGHT = 34.f;
    constexpr float HELP_W = 34.f;
    constexpr float HELP_X = DISMISS_X - 8.f - HELP_W;
    constexpr float HELP_Y = DISMISS_Y;
    constexpr float FOOT_Y = CARD_BOTTOM + 10.f;
    constexpr float FOOT_H = 30.f;
    constexpr float FOOT_GAP = 6.f;
    constexpr float FOOT_MINI_W = 44.f;
    constexpr float FOOT_CONF_W = 44.f;
    constexpr float LANG_W = TAB_ITEM_W - FOOT_MINI_W - FOOT_CONF_W - FOOT_GAP * 2.f;
    constexpr float LANG_X = TAB_ITEM_X + FOOT_MINI_W + FOOT_CONF_W + FOOT_GAP * 2.f;

    constexpr int THEMES_PER_ROW = 12;
    constexpr int THEME_ROW_COUNT = (THEME_COUNT + THEMES_PER_ROW - 1) / THEMES_PER_ROW;
    constexpr float SWATCH_PITCH = 44.f;
    constexpr float SWATCH_RADIUS = 16.f;
    constexpr float SWATCH_HIT = 40.f;
    constexpr float SWATCH_ROW_PITCH = 40.f;
    constexpr float SWATCH_X = CONTENT_X + CONTENT_WIDTH * 0.5f - static_cast<float>(THEMES_PER_ROW - 1) * SWATCH_PITCH * 0.5f;
    constexpr float SWATCH_Y = 284.f;
    constexpr float THEME_LABEL_Y = 312.f;
    constexpr float SETTINGS_DIVIDER_TOP = 218.f;
    constexpr float SETTINGS_DIVIDER_BOTTOM = 119.f;

    constexpr float CREDITS_CARD_WIDTH = 452.f;
    constexpr float CREDITS_CARD_HEIGHT = 442.f;
    constexpr float SOUND_CARD_WIDTH = 452.f;
    constexpr float SOUND_CARD_HEIGHT = 424.f;
    constexpr float SOUND_VOLUME_STEP = 0.05f;
    constexpr int SOUND_COLUMNS = 5;
    constexpr int SOUND_BAR_SLICES = 48;
    constexpr float SETTINGS_ROW_Y[2] = { 192.f, 144.f };
    constexpr float SETTINGS_NAME_SCALE = 0.32f;
    constexpr float SETTINGS_VALUE_SCALE = 0.32f;
    constexpr float SETTINGS_STEP_SCALE = 0.32f;
    constexpr float SETTINGS_CAPTION_SCALE = 0.18f;
    constexpr float SETTINGS_BUTTON_SCALE = 0.32f;
    constexpr int SETTINGS_CELL_COUNT = 4;
    constexpr float SETTINGS_CELL_GAP = 10.f;
    constexpr float SETTINGS_CELL_WIDTH = (CONTENT_WIDTH - 32.f - SETTINGS_CELL_GAP) * 0.5f;
    constexpr int SETTINGS_STEP_CELL_COUNT = 3;

    constexpr int MODE_ICON_COUNT = 8;
    constexpr float MODE_ICON_STEP = 32.f;
    constexpr float MODE_ICON_SIZE = 28.f;
    constexpr float MODE_ICON_X =
        CONTENT_X + (CONTENT_WIDTH - MODE_ICON_STEP * static_cast<float>(MODE_ICON_COUNT)) * 0.5f;
    constexpr float MODE_ICON_Y = 240.f;

    constexpr float CONFIG_BUTTON_Y = 100.f;
    constexpr float CONFIG_BUTTON_WIDTH = 120.f;
    constexpr float CONFIG_BUTTON_HEIGHT = 34.f;
    constexpr float CONFIG_BUTTON_X = CONTENT_X + 16.f;
    constexpr float CONFIG_BUTTON_GAP = 10.f;
    constexpr float CONFIG_EXPORT_X = CONFIG_BUTTON_X + CONFIG_BUTTON_WIDTH + CONFIG_BUTTON_GAP;

    constexpr int CHIP_COUNT = 3;
    constexpr float CHIP_WIDTH = 118.f;
    constexpr float CHIP_HEIGHT = 30.f;
    constexpr float CHIP_GAP = 3.f;
    constexpr float CHIP_Y = 22.f;
    constexpr float CHIP_X = CONTENT_X;
    constexpr float TERMINAL_Y = 22.f;
    constexpr float TERMINAL_WIDTH = 118.f;
    constexpr float TERMINAL_HEIGHT = 30.f;
    constexpr float TERMINAL_X = CONTENT_RIGHT - TERMINAL_WIDTH;

    ccColor4F color4(int red, int green, int blue, int alpha = 255) {
        return ccc4f(red / 255.f, green / 255.f, blue / 255.f, alpha / 255.f);
    }

    ccColor3B color3(int red, int green, int blue) {
        return ccc3(static_cast<GLubyte>(red), static_cast<GLubyte>(green), static_cast<GLubyte>(blue));
    }

    ccColor4F color4(ccColor3B color, int alpha = 255) {
        return ccc4f(color.r / 255.f, color.g / 255.f, color.b / 255.f, alpha / 255.f);
    }

    ccColor3B hexColor(int rgb) {
        return color3((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    }

    bool jsonInt(std::string const& json, char const* key, int& out) {
        std::string needle = std::string("\"") + key + "\"";
        size_t pos = json.find(needle);
        if (pos == std::string::npos) {
            return false;
        }
        pos = json.find(':', pos + needle.size());
        if (pos == std::string::npos) {
            return false;
        }
        ++pos;
        while (pos < json.size() && (json[pos] == ' ' || json[pos] == '\t' || json[pos] == '\n' || json[pos] == '\r')) {
            ++pos;
        }
        bool negative = false;
        if (pos < json.size() && (json[pos] == '-' || json[pos] == '+')) {
            negative = json[pos] == '-';
            ++pos;
        }
        if (pos >= json.size() || !std::isdigit(static_cast<unsigned char>(json[pos]))) {
            return false;
        }
        long long value = 0;
        while (pos < json.size() && std::isdigit(static_cast<unsigned char>(json[pos]))) {
            value = value * 10 + static_cast<long long>(json[pos] - '0');
            ++pos;
            if (value > 10000000) {
                break;
            }
        }
        out = static_cast<int>(negative ? -value : value);
        return true;
    }

    ccColor3B accentColor() {
        return getUIPrimaryColor();
    }

    float launcherOpacity() {
        if (!isMobileHost()) {
            return 1.f;
        }
        return std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("mobile-launcher-opacity")), 0.1f, 1.f);
    }

    float launcherSize() {
        if (!isMobileHost()) {
            return 1.f;
        }
        return std::clamp(static_cast<float>(Mod::get()->getSettingValue<double>("mobile-launcher-size")), 0.5f, 2.f);
    }

    bool launcherGlow() {
        if (potatoMode()) {
            return false;
        }
        if (!isMobileHost()) {
            return true;
        }
        return Mod::get()->getSettingValue<bool>("mobile-launcher-glow");
    }

    ccColor3B launcherColor() {
        return ccColor3B(229, 35, 43);
    }

    char const* floatToggleText() {
        return showFloatingLauncher() ? "button on" : "button off";
    }


    ccColor3B secondaryColor() {
        return getUISecondaryColor();
    }

    ccColor3B warningColor() {
        return color3(255, 176, 102);
    }

    ccColor3B blendTextColor(float factor) {
        ccColor3B base = getUITextColor();
        return color3(static_cast<int>(base.r * factor), static_cast<int>(base.g * factor), static_cast<int>(base.b * factor));
    }

    ccColor3B mixColor(ccColor3B from, ccColor3B to, float t) {
        t = std::clamp(t, 0.f, 1.f);
        auto blend = [t](unsigned char a, unsigned char b) {
            return static_cast<unsigned char>(static_cast<float>(a) + (static_cast<float>(b) - static_cast<float>(a)) * t);
        };
        return color3(blend(from.r, to.r), blend(from.g, to.g), blend(from.b, to.b));
    }

    ccColor3B softTextColor() {
        return blendTextColor(0.68f);
    }

    ccColor3B soundVolumeColor(float volume) {
        float const position = std::clamp(volume / SOUND_VOLUME_MAX, 0.f, 1.f);
        ccColor3B const yellow = color3(255, 214, 64);
        ccColor3B const red = color3(255, 58, 48);
        if (position <= 0.5f) {
            return mixColor(accentColor(), yellow, position * 2.f);
        }
        return mixColor(yellow, red, (position - 0.5f) * 2.f);
    }

    int soundVolumeAlpha(float volume) {
        float const level = std::clamp(volume, 0.f, 1.f);
        return static_cast<int>(std::lround(128.f + 127.f * level));
    }

    ccColor3B logTextColor() {
        return getUITextColor();
    }

    ccColor3B faintTextColor() {
        return blendTextColor(0.46f);
    }

    bool lightSurface() {
        ccColor3B surface = getUISurfaceColor();
        float const luminance = 0.299f * surface.r + 0.587f * surface.g + 0.114f * surface.b;
        return luminance > 145.f;
    }

    ccColor4F panelTint(int alpha) {
        return lightSurface() ? color4(0, 0, 0, alpha) : color4(255, 255, 255, alpha);
    }

    ccColor3B onSurfaceStrong() {
        return lightSurface() ? color3(24, 25, 30) : color3(244, 245, 250);
    }

    char const* displayFont() {
        static char const* font = geode::cocos::fileExistsInSearchPaths("afterflow-display.fnt"_spr) ? "afterflow-display.fnt"_spr : "bigFont.fnt";
        return font;
    }

    char const* bodyFont() {
        static char const* font = geode::cocos::fileExistsInSearchPaths("afterflow-body.fnt"_spr) ? "afterflow-body.fnt"_spr : "bigFont.fnt";
        return font;
    }

    bool uiSpanish() {
        return Mod::get()->getSettingValue<std::string>("ui-language") == "es";
    }

    std::string tr2(char const* en, char const* es) {
        return uiSpanish() ? std::string(es) : std::string(en);
    }

    std::string loc(std::string const& text) {
        if (text.empty() || !uiSpanish()) {
            return text;
        }
        static std::unordered_map<std::string, std::string> const table = {
            {"0 events", "0 eventos"}, {"events", "eventos"}, {"event", "evento"},
            {"activity log", "registro de actividad"}, {"all auto", "todo auto"}, {"all modes", "todos los modos"},
            {"appearance", "apariencia"}, {"assist off", "asistencia apagada"},
            {"buffer off", "buffer apagado"}, {"buffer on", "buffer activo"}, {"button look", "estilo de botón"},
            {"click sound off", "sonido de clic apagado"}, {"click sound on", "sonido de clic activo"},
            {"release sound off", "sonido al soltar apagado"}, {"release sound on", "sonido al soltar activo"},
            {"clipboard is empty", "el portapapeles está vacío"}, {"clipboard is not a config", "el portapapeles no tiene una configuración"},
            {"console", "consola"}, {"control panel", "panel de control"}, {"copied", "copiado"}, {"copy", "copiar"},
            {"credits", "créditos"}, {"custom click sounds", "sonidos de clic"}, {"custom stage limit reached", "límite de etapas personalizadas"},
            {"custom stages", "etapas personalizadas"}, {"cycle stages", "cambiar etapa"}, {"done", "listo"}, {"down", "abajo"},
            {"drag or scroll to move - tap the list to jump back to latest", "arrastra o desplaza para moverte - toca la lista para volver al final"},
            {"every mode follows the stage again", "todos los modos siguen la etapa otra vez"}, {"expand", "ampliar"},
            {"export", "exportar"}, {"export failed", "error al exportar"}, {"exported to clipboard", "exportado al portapapeles"},
            {"failed", "falló"}, {"font", "texto"}, {"glass", "cristal"}, {"glow", "brillo"}, {"go straight", "ir recto"},
            {"hold per click", "duración por clic"}, {"idle", "en espera"}, {"import", "importar"},
            {"key capture cancelled", "captura de tecla cancelada"}, {"key tap", "tocar tecla"}, {"key unbound", "tecla sin asignar"},
            {"level", "nivel"}, {"log", "registro"}, {"match speed", "igualar velocidad"}, {"modes", "modos"}, {"next", "siguiente"},
            {"no known keys found", "no se encontraron teclas"}, {"off", "no"}, {"on", "sí"}, {"orb buffer", "orb buffer"},
            {"panel", "panel"}, {"path", "ruta"}, {"player 1 click", "clic jugador 1"}, {"player 2 click", "clic jugador 2"},
            {"previous stage", "etapa anterior"}, {"quick start", "inicio rápido"},
            {"raw input / stage disabled", "entrada directa / etapa desactivada"}, {"raw input, nothing is buffered", "entrada directa, sin buffer"},
            {"remove", "quitar"}, {"settings", "ajustes"}, {"skip", "saltar"}, {"sounds", "sonidos"},
            {"spam assist", "asistente de spam"}, {"stage", "etapa"}, {"style", "estilo"}, {"theme", "tema"},
            {"tap + custom to make an editable copy of this stage", "toca + custom para crear una copia editable de esta etapa"},
            {"tap a mode to turn it on or off, - / + sets its cps", "toca un modo para activarlo o apagarlo, - / + cambia sus cps"},
            {"tap a sound to hear it and pick it", "toca un sonido para oírlo y elegirlo"},
            {"tap a stage above to apply it", "toca una etapa arriba para aplicarla"},
            {"ticks per mode", "ticks por modo"}, {"toggle click sound", "activar sonido de clic"},
            {"top row -5 / +5, bottom row - / +, tap the tile for auto", "arriba -5 / +5, abajo - / +, toca el recuadro para auto"},
            {"trigger cps", "cps de activación"}, {"unbound", "sin asignar"}, {"unknown", "desconocido"}, {"up", "arriba"},
            {"version check", "versión"}, {"volume", "volumen"}, {"waiting for key press...", "esperando una tecla..."},
            {"waiting for key press...  esc cancels, backspace clears", "esperando una tecla...  esc cancela, retroceso borra"},
            {"waiting for your spam", "esperando tu spam"}, {"wave angle", "ángulo de wave"}, {"wave path", "ruta de wave"},
            {"40 clicks for every device, press and release, volume up to 200%", "40 clics para cualquier dispositivo, al presionar y soltar, volumen hasta 200%"},
            {"mobile - 20 sounds", "móvil - 20 sonidos"}, {"pc - 20 sounds", "pc - 20 sonidos"},
            {"after dav - who put it together", "after dav - quiénes lo hicieron"},
            {"original creator - built the mod", "creador original - hizo el mod"},
            {"modified version - changed limits and more", "versión modificada - límites y más"},
            {"baller.w21 - mobile support and a ton of stuff", "baller.w21 - soporte móvil y muchísimo más"},
            {"nyxx6_1 - a ton of ideas", "nyxx6_1 - un montón de ideas"},
            {"the liquid glass style - port of the community fork", "el estilo liquid glass - port del fork de la comunidad"},
            {"helping", "ayudando"}, {"host os", "sistema"}, {"drop", "gota"},
            {"preferences", "preferencias"}, {"look", "aspecto"}, {"colors", "colores"}, {"keys", "teclas"}, {"stages", "etapas"},
            {"system", "sistema"}, {"classic", "clásico"}, {"glass", "cristal"}, {"glow", "brillo"},
            {"interface sounds", "sonidos de interfaz"}, {"panel scale", "tamaño del panel"}, {"font scale", "tamaño del texto"},
            {"performance protection", "protección de rendimiento"}, {"terminal", "terminal"},
            {"check for updates", "buscar actualizaciones"}, {"release sound", "sonido al soltar"},
            {"click sound", "sonido de clic"}, {"floating button", "botón flotante"}, {"cycle stages", "cambiar etapa"},
            {"press a key...", "pulsa una tecla..."},
            {"tap a row, then press a key. esc cancels, backspace clears", "toca una fila y pulsa una tecla. esc cancela, retroceso borra"},
            {"tap a color to apply it", "toca un color para aplicarlo"},
            {"safe mode", "modo seguro"}, {"safe mode on", "modo seguro activo"}, {"safe mode off", "modo seguro apagado"},
            {"potato", "patata"}, {"copy diagnostics", "copiar diagnóstico"}, {"diagnostics", "diagnóstico"},
            {"diagnostics copied", "diagnóstico copiado"}, {"diagnostics failed", "error al copiar"},
            {"blurry", "borroso"}, {"pixelated", "pixelado"}, {"mixed", "mixto"}, {"resolution", "resolución"},
            {"msaa 4x on", "msaa 4x activo"}, {"msaa 4x off", "msaa 4x apagado"}, {"msaa 4x n/a", "msaa 4x no disponible"},
            {"full resolution", "resolución completa"},
            {"pick a render mode, set the resolution with - / + or tap a preset", "elige un modo de render, ajusta la resolución con - / + o toca un preset"},
        };
        auto found = table.find(text);
        if (found != table.end()) {
            return found->second;
        }
        static std::pair<char const*, char const*> const prefixes[] = {
            {"key ", "tecla "}, {"stage: ", "etapa: "}, {"custom ", "personalizada "}, {"spamming ", "spam a "},
            {"you ", "tú "}, {"imported ", "importados "}, {"floating button glass ", "cristal del botón flotante "},
        };
        for (auto const& [from, to] : prefixes) {
            size_t const length = std::char_traits<char>::length(from);
            if (text.compare(0, length, from) == 0) {
                std::string out = std::string(to) + text.substr(length);
                size_t const values = out.rfind(" values");
                if (values != std::string::npos && values + 7 == out.size()) {
                    out.replace(values, 7, " valores");
                }
                return out;
            }
        }
        return text;
    }

    template <class L>
    void locSet(L* label, char const* text) {
        label->setString(loc(text ? text : "").c_str());
    }

    template <class L>
    void locSet(L* label, std::string const& text) {
        label->setString(loc(text).c_str());
    }

    void showTabHelp(int tab) {
        bool const es = uiSpanish();
        char const* titles[2][6] = {
            { "log", "stage", "settings", "modes", "spam assist", "fps" },
            { "registro", "etapa", "ajustes", "modos", "asistente de spam", "fps" },
        };
        char const* bodies[2][6] = {
            {
                "A live feed of everything After Dav does: stage changes, saved clicks, predictions and update checks.\nCOPY puts the log on your clipboard.\nEXPAND opens a bigger log view you can scroll.\nSAFE MODE keeps the levels you pass from counting as completed.\nTERMINAL opens the log in its own window (PC only).",
                "A stage is how many ticks After Dav may hold a click back to fix it. 4 ticks is one frame at 60 fps.\nHigher stages fix earlier clicks but cost more performance.\nThe last stage (raw) turns the assist off and sends your clicks untouched.\n+ custom copies the selected stage so you can edit its delay, up to 4 custom stages.",
                "Theme: 24 colors for the whole panel, red is the default.\nGlow, style (glass, classic or potato), panel size and font size.\nSounds picks your click sound. Click sound, button look and button on/off are in the top row.\nExport copies your setup as text, import loads it back.\nTutorial replays the quick tour. Diagnostics copies version, device, settings and the last log lines for a bug report.\nCredits shows who made the mod.",
                "Ticks per mode lets each vehicle (cube, ship, ball, ufo, wave, robot, spider, swing) use its own delay instead of the stage one.\nAuto means that mode follows the stage.\nTop row -5 / +5, bottom row - / +, tap a tile to go back to auto.",
                "Hold your spam and the mod clicks for you at a steady, even rate. Stop and you get the button back.\nTrigger cps: how fast you must spam to start it (3 to 50).\nQuick start: takes over after 2 clicks instead of 3.\nGo straight: ship, wave, ufo and swing keep their height.\nMatch speed: copies your own spam speed.\nEach mode tile turns it on or off and sets its cps.",
                "Draws the whole game at a lower resolution to gain fps, then stretches it to your screen. The panel stays sharp.\nResolution goes from 100% (normal) down to 20%. Use - / + or tap a preset.\nBlurry smooths the stretched image. Pixelated keeps hard square pixels. Mixed blends both looks.\nMSAA 4x smooths jagged edges (Windows only).\nBelow the controls you can see how many pixels the game is really drawing.\nThe two buttons at the bottom switch between the resolution page and the simple mode page.\nSIMPLE MODE: the big button turns it on or off. Then pick what to remove: player particles, effect particles (portals, pads, orbs), level particles (decoration), icon trail, fade trail, rings, impacts, spawn effect, or hide the wave trail. Each option works alone or together.\nBetter culling skips drawing particles outside the screen. The wave trail stays visible unless you hide it. ALL BUT WAVE picks everything except the wave, NONE clears every option.",
            },
            {
                "Registro en vivo de todo lo que hace After Dav: cambios de etapa, clics guardados, predicciones y búsqueda de actualizaciones.\nCOPIAR pasa el registro al portapapeles.\nAMPLIAR abre una vista más grande con desplazamiento.\nSAFE MODE evita que los niveles que pases cuenten como completados.\nTERMINAL abre el registro en su propia ventana (solo PC).",
                "Una etapa es cuántos ticks puede retener After Dav un clic para corregirlo. 4 ticks es un frame a 60 fps.\nLas etapas altas corrigen clics más adelantados pero gastan más rendimiento.\nLa última etapa (raw) apaga la asistencia y manda tus clics sin tocar.\n+ custom copia la etapa elegida para que edites su retraso, hasta 4 etapas personalizadas.",
                "Tema: 24 colores para todo el panel, el rojo es el de fábrica.\nBrillo, estilo (cristal, clásico o patata), tamaño del panel y del texto.\nSonidos elige el sonido de tu clic. El sonido de clic, el estilo del botón y el botón flotante están en la fila de arriba.\nExportar copia tu configuración como texto, importar la carga de nuevo.\nTutorial repite el recorrido rápido. Diagnóstico copia versión, dispositivo, ajustes y las últimas líneas del registro para reportar un fallo.\nCréditos muestra quién hizo el mod.",
                "Ticks por modo deja que cada vehículo (cube, ship, ball, ufo, wave, robot, spider, swing) use su propio retraso en vez del de la etapa.\nAuto significa que ese modo sigue la etapa.\nFila de arriba -5 / +5, abajo - / +, toca un recuadro para volver a auto.",
                "Mantén tu spam y el mod clickea por ti a un ritmo constante y parejo. Cuando paras, recuperas el botón.\nCps de activación: qué tan rápido debes spamear para que empiece (3 a 50).\nInicio rápido: toma el control tras 2 clics en vez de 3.\nIr recto: ship, wave, ufo y swing mantienen su altura.\nIgualar velocidad: copia tu propia velocidad de spam.\nCada recuadro de modo lo activa o apaga y fija sus cps.",
                "Dibuja todo el juego a menor resolución para ganar fps y lo estira a tu pantalla. El panel se ve nítido igual.\nLa resolución va de 100% (normal) a 20%. Usa - / + o toca un preset.\nBorroso suaviza la imagen estirada. Pixelado deja píxeles cuadrados duros. Mixto combina ambos looks.\nMSAA 4x suaviza los bordes dentados (solo Windows).\nDebajo de los controles ves cuántos píxeles dibuja realmente el juego.\nLos dos botones de abajo cambian entre la página de resolución y la del modo simple.\nMODO SIMPLE: el botón grande lo activa o apaga. Luego elige qué quitar: partículas del jugador, de efectos (portales, pads, orbes), del nivel (decoración), trail del icono, trail fade, anillos, impactos, efecto de spawn, o inclusive ocultar el trail del wave. Cada opción funciona sola o junto a otras.\nMejor culling evita dibujar partículas fuera de la pantalla. El trail del wave se queda visible salvo que lo ocultes. TODO MENOS WAVE elige todo menos el wave, NINGUNO limpia todas las opciones.",
            },
        };
        int const index = std::clamp(tab, 0, 5);
        std::string const title = titles[es ? 1 : 0][index];
        std::string const body = bodies[es ? 1 : 0][index];
        FLAlertLayer::create(nullptr, title.c_str(), body.c_str(), es ? "Entendido" : "Got it", nullptr, 460.f)->show();
    }

    CCLabelBMFont* makeLabel(std::string const& text, bool isDisplay, float scale, ccColor3B color) {
        auto* label = CCLabelBMFont::create(loc(text).c_str(), isDisplay ? displayFont() : bodyFont());
        if (!label) {
            return nullptr;
        }
        label->setScale(scale * getUIFontScale());
        label->setColor(color);
        if (auto* texture = label->getTexture()) {
            texture->setAntiAliasTexParameters();
        }
        return label;
    }

    CCDrawNode* makeDrawNode() {
        auto* node = CCDrawNode::create();
        if (node) {
            node->setBlendFunc({ GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA });
        }
        return node;
    }

    class ThemedLogo : public CCSprite {
    public:
        static ThemedLogo* create() {
            auto* node = new ThemedLogo();
            if (node && node->init()) {
                node->autorelease();
                return node;
            }
            CC_SAFE_DELETE(node);
            return nullptr;
        }

        bool init() override {
            if (!CCSprite::initWithFile("afterflow-logo-base.png"_spr)) {
                return false;
            }
            m_detail = CCSprite::create("afterflow-logo-detail.png"_spr);
            if (m_detail) {
                m_detail->setAnchorPoint(CCPoint(0.f, 0.f));
                m_detail->setPosition(CCPoint(0.f, 0.f));
                this->addChild(m_detail, 1);
            }
            return true;
        }

        void setOverrideColor(ccColor3B color) {
            m_override = color;
            m_hasOverride = true;
        }

        void draw() override {
            setColor(m_hasOverride ? m_override : getUIPrimaryColor());
            if (m_detail) {
                m_detail->setOpacity(getOpacity());
                m_detail->setBlendFunc(getBlendFunc());
            }
            CCSprite::draw();
        }

    private:
        CCSprite* m_detail = nullptr;
        ccColor3B m_override = ccColor3B(255, 255, 255);
        bool m_hasOverride = false;
    };

    CCSprite* makeLogoMark(float size, ccColor3B const* overrideColor = nullptr) {
        CCSprite* sprite = ThemedLogo::create();
        if (!sprite) {
            sprite = CCSprite::create("afterflow-logo.png"_spr);
        }
        if (!sprite) {
            return nullptr;
        }
        if (overrideColor) {
            if (auto* themed = typeinfo_cast<ThemedLogo*>(sprite)) {
                themed->setOverrideColor(*overrideColor);
            }
        }
        auto content = sprite->getContentSize();
        float longestSide = std::max(content.width, content.height);
        if (longestSide > 0.f) {
            sprite->setScale(size / longestSide);
        }
        return sprite;
    }

    CCNode* makeGlowingLogo(float size, float opacity = 1.f, ccColor3B const* tint = nullptr, bool withGlow = true) {
        auto* node = CCNode::create();
        node->setContentSize(CCSize(size, size));
        node->setAnchorPoint(CCPoint(0.5f, 0.5f));
        ccColor3B const glowColor = tint ? *tint : getUIPrimaryColor();
        if (auto* glow = withGlow ? makeDrawNode() : nullptr) {
            for (int ring = 4; ring >= 1; --ring) {
                float const spread = size * 0.06f * static_cast<float>(ring);
                int const alpha = static_cast<int>((8 + (4 - ring) * 5) * opacity);
                glow->drawCircle(
                    CCPoint(size * 0.5f, size * 0.5f),
                    size * 0.5f + spread,
                    color4(glowColor, alpha),
                    0.f,
                    color4(0, 0, 0, 0),
                    40
                );
            }
            node->addChild(glow, 0);
        }
        if (auto* sprite = makeLogoMark(size, tint)) {
            sprite->setPosition(CCPoint(size * 0.5f, size * 0.5f));
            sprite->setOpacity(static_cast<GLubyte>(255.f * opacity));
            node->addChild(sprite, 1);
        }
        return node;
    }

    CCNode* makeBrandWordmark(std::string const& text, float scale) {
        auto* root = CCNode::create();
        ccColor3B const from = getUIPrimaryColor();
        ccColor3B const to = getUISecondaryColor();
        ccColor3B const surface = getUISurfaceColor();
        float const surfaceLuma = 0.299f * surface.r + 0.587f * surface.g + 0.114f * surface.b;
        float cursor = 0.f;
        int const count = static_cast<int>(text.size());
        for (int index = 0; index < count; ++index) {
            float const t = count > 1 ? static_cast<float>(index) / static_cast<float>(count - 1) : 0.f;
            ccColor3B letter = mixColor(from, to, t);
            float const letterLuma = 0.299f * letter.r + 0.587f * letter.g + 0.114f * letter.b;
            if (std::abs(letterLuma - surfaceLuma) < 60.f) {
                letter = mixColor(letter, onSurfaceStrong(), 0.6f);
            }
            std::string const glyph(1, text[static_cast<size_t>(index)]);
            auto* main = makeLabel(glyph, true, scale, letter);
            if (!main) {
                continue;
            }
            float const width = main->getContentSize().width * main->getScale();
            float const centerX = cursor + width * 0.5f;
            main->setAnchorPoint(CCPoint(0.5f, 0.5f));
            main->setPosition(CCPoint(centerX, 0.f));
            if (auto* wideGlow = makeLabel(glyph, true, scale * 1.18f, accentColor())) {
                wideGlow->setAnchorPoint(CCPoint(0.5f, 0.5f));
                wideGlow->setPosition(CCPoint(centerX, 0.f));
                wideGlow->setOpacity(26);
                root->addChild(wideGlow, 0);
            }
            if (auto* nearGlow = makeLabel(glyph, true, scale * 1.08f, accentColor())) {
                nearGlow->setAnchorPoint(CCPoint(0.5f, 0.5f));
                nearGlow->setPosition(CCPoint(centerX, 0.f));
                nearGlow->setOpacity(64);
                root->addChild(nearGlow, 1);
            }
            root->addChild(main, 2);
            cursor += width;
        }
        return root;
    }

    void drawCurvedRectFlat(CCDrawNode* node, CCRect const& rect, float radius, ccColor4F fill, ccColor4F border, float borderWidth) {
        if (!node || rect.size.width <= 0.f || rect.size.height <= 0.f) {
            return;
        }
        float left = rect.getMinX();
        float right = rect.getMaxX();
        float bottom = rect.getMinY();
        float top = rect.getMaxY();
        radius = std::clamp(radius, 0.f, std::min(rect.size.width, rect.size.height) * 0.5f);
        if (radius <= 0.01f) {
            CCPoint points[4] = {
                CCPoint(left, bottom),
                CCPoint(right, bottom),
                CCPoint(right, top),
                CCPoint(left, top),
            };
            node->drawPolygon(points, 4, fill, borderWidth, border);
            return;
        }

        constexpr int SEGMENTS = 12;
        constexpr float PI = 3.14159265358979323846f;
        CCPoint points[4 * (SEGMENTS + 1)];
        int count = 0;
        auto addArc = [&](float centerX, float centerY, float startAngle, float endAngle) {
            for (int index = 0; index <= SEGMENTS; ++index) {
                float angle = startAngle + (endAngle - startAngle) * static_cast<float>(index) / static_cast<float>(SEGMENTS);
                points[count++] = CCPoint(centerX + std::cos(angle) * radius, centerY + std::sin(angle) * radius);
            }
        };
        addArc(right - radius, bottom + radius, -PI * 0.5f, 0.f);
        addArc(right - radius, top - radius, 0.f, PI * 0.5f);
        addArc(left + radius, top - radius, PI * 0.5f, PI);
        addArc(left + radius, bottom + radius, PI, PI * 1.5f);
        CCPoint filtered[4 * (SEGMENTS + 1)];
        int filteredCount = 0;
        auto isNear = [](CCPoint const& first, CCPoint const& second) {
            return std::abs(first.x - second.x) < 0.05f && std::abs(first.y - second.y) < 0.05f;
        };
        for (int index = 0; index < count; ++index) {
            if (filteredCount == 0 || !isNear(points[index], filtered[filteredCount - 1])) {
                filtered[filteredCount++] = points[index];
            }
        }
        if (filteredCount > 1 && isNear(filtered[0], filtered[filteredCount - 1])) {
            --filteredCount;
        }
        if (filteredCount < 3) {
            return;
        }
        node->drawPolygon(filtered, static_cast<unsigned int>(filteredCount), fill, borderWidth, border);
    }

    namespace glass {
        constexpr float POWER = 3.f;
        constexpr float BLUR_RADIUS = 2.f;
        constexpr float DOWNSCALE = 0.5f;
        constexpr int BLUR_ITERATIONS = 2;
        constexpr int BATCH_TAG = 0x61A55;

        GLuint g_lensProgram = 0;
        GLuint g_blurProgram = 0;
        bool g_programsFailed = false;
        CCRenderTexture* g_backdrop = nullptr;

        char const* const BLUR_VERTEX =
            "attribute vec4 a_position;\n"
            "attribute vec2 a_texCoord;\n"
            "varying vec2 v_uv;\n"
            "void main() { gl_Position = vec4(a_position.xy, 0.0, 1.0); v_uv = a_texCoord; }\n";
        char const* const BLUR_FRAGMENT =
            "#ifdef GL_ES\nprecision highp float;\n#endif\n"
            "varying vec2 v_uv;\n"
            "uniform sampler2D u_texture;\n"
            "uniform vec2 u_direction;\nuniform vec2 u_resolution;\n"
            "void main() {\n"
            "  vec2 off1 = vec2(1.411764705882353) * u_direction / u_resolution;\n"
            "  vec2 off2 = vec2(3.2941176470588234) * u_direction / u_resolution;\n"
            "  vec2 off3 = vec2(5.176470588235294) * u_direction / u_resolution;\n"
            "  vec4 c = texture2D(u_texture, v_uv) * 0.1964825501511404;\n"
            "  c += texture2D(u_texture, v_uv + off1) * 0.2969069646728344;\n"
            "  c += texture2D(u_texture, v_uv - off1) * 0.2969069646728344;\n"
            "  c += texture2D(u_texture, v_uv + off2) * 0.09447039785044732;\n"
            "  c += texture2D(u_texture, v_uv - off2) * 0.09447039785044732;\n"
            "  c += texture2D(u_texture, v_uv + off3) * 0.010381362401148057;\n"
            "  c += texture2D(u_texture, v_uv - off3) * 0.010381362401148057;\n"
            "  gl_FragColor = vec4(c.rgb, 1.0);\n"
            "}\n";

        char const* const LENS_VERTEX =
            "attribute vec4 a_position;\n"
            "uniform mat4 u_mvp;\n"
            "uniform vec2 u_origin;\nuniform vec2 u_size;\n"
            "varying vec2 v_local;\nvarying vec2 v_screen;\nvarying vec2 v_center;\n"
            "void main() {\n"
            "  vec4 pos = u_mvp * vec4(a_position.xy, 0.0, 1.0);\n"
            "  gl_Position = pos;\n"
            "  v_local = a_position.xy - u_origin;\n"
            "  v_screen = pos.xy / pos.w * 0.5 + 0.5;\n"
            "  vec4 c = u_mvp * vec4(u_origin + u_size * 0.5, 0.0, 1.0);\n"
            "  v_center = c.xy / c.w * 0.5 + 0.5;\n"
            "}\n";
        char const* const LENS_FRAGMENT =
            "#ifdef GL_ES\nprecision highp float;\n#endif\n"
            "varying vec2 v_local;\nvarying vec2 v_screen;\nvarying vec2 v_center;\n"
            "uniform sampler2D u_texture;\n"
            "uniform vec2 u_size;\nuniform float u_radius;\nuniform float u_pixel;\n"
            "uniform vec4 u_tint;\nuniform vec2 u_look;\nuniform vec2 u_uvPerLocal;\nuniform float u_adapt;\nuniform float u_light;\n"
            "uniform vec3 u_floorColor;\nuniform float u_floor;\n"
            "const float POWER = 3.0;\n"
            "const float A = 0.7; const float B = 2.3; const float C = 5.2; const float D = 6.9; const float FPOW = 1.0;\n"
            "const float NOISE = 0.0;\n"
            "const float GLOW_WEIGHT = 0.3; const float GLOW_BIAS = 0.0; const float GLOW_EDGE0 = 0.06; const float GLOW_EDGE1 = 0.0;\n"
            "float sdSuperellipse(vec2 p, float n, float r) {\n"
            "  vec2 a = abs(p);\n"
            "  float num = pow(a.x, n) + pow(a.y, n) - pow(r, n);\n"
            "  float den = n * sqrt(pow(a.x, 2.0 * n - 2.0) + pow(a.y, 2.0 * n - 2.0)) + 0.00001;\n"
            "  return num / den;\n"
            "}\n"
            "float sdShape(vec2 p) {\n"
            "  vec2 q = abs(p) - (u_size * 0.5 - vec2(u_radius));\n"
            "  if (q.x > 0.0 && q.y > 0.0) return sdSuperellipse(q, POWER, u_radius);\n"
            "  return max(q.x, q.y) - u_radius;\n"
            "}\n"
            "float f(float x) { return 1.0 - B * pow(C * 2.718281828459045, -D * x - A); }\n"
            "float rand(vec2 co) { return fract(sin(dot(co, vec2(12.9898, 78.233))) * 43758.5453); }\n"
            "void main() {\n"
            "  vec2 p = v_local - u_size * 0.5;\n"
            "  float sd = sdShape(p);\n"
            "  float alpha = clamp(0.5 - sd * u_pixel, 0.0, 1.0);\n"
            "  if (alpha <= 0.0) discard;\n"
            "  float halfMin = 0.5 * min(u_size.x, u_size.y);\n"
            "  float dist = max(-sd, 0.0) / halfMin;\n"
            "  float bend = pow(clamp(f(dist), 0.0, 1.0), FPOW);\n"
            "  vec2 g = vec2(sdShape(p + vec2(0.5, 0.0)) - sdShape(p - vec2(0.5, 0.0)), sdShape(p + vec2(0.0, 0.5)) - sdShape(p - vec2(0.0, 0.5)));\n"
            "  vec2 n = g / (length(g) + 0.0001);\n"
            "  float push = min((1.0 - bend) * halfMin * 0.9, 16.0);\n"
            "  float zoom = mix(0.88, 1.0, clamp((0.5 * max(u_size.x, u_size.y) - 20.0) / 80.0, 0.0, 1.0));\n"
            "  vec2 uv = v_screen + (v_screen - v_center) * (zoom - 1.0) - n * push * u_uvPerLocal;\n"
            "  uv = clamp(uv, vec2(0.001), vec2(0.999));\n"
            "  vec3 col = texture2D(u_texture, uv).rgb + vec3(rand(gl_FragCoord.xy * 1e-3) - 0.5) * NOISE;\n"
            "  float lum = dot(col, vec3(0.299, 0.587, 0.114));\n"
            "  col = u_adapt > 0.0 ? col * (1.0 - 0.62 * smoothstep(0.28, 0.95, lum))\n"
            "                      : mix(col, vec3(1.0), 0.55 * (1.0 - smoothstep(0.05, 0.6, lum)));\n"
            "  col = mix(col, u_floorColor, u_floor);\n"
            "  float angle = atan(p.y / u_size.y, p.x / u_size.x);\n"
            "  col *= sin(angle - u_light) * GLOW_WEIGHT * smoothstep(GLOW_EDGE0, GLOW_EDGE1, dist) + 1.0 + GLOW_BIAS;\n"
            "  col = mix(col, u_tint.rgb, u_tint.a) + u_look.y + (1.0 - bend) * 0.22;\n"
            "  float rim = clamp(1.0 - (-sd * u_pixel) / 1.6, 0.0, 1.0);\n"
            "  col += rim * u_look.x * (0.2 + 0.8 * abs(sin(angle - u_light)));\n"
            "  gl_FragColor = vec4(col, alpha);\n"
            "}\n";

        GLuint compileShader(GLenum type, char const* source, char const* label) {
            GLuint shader = glCreateShader(type);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);
            GLint ok = 0;
            glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
            if (!ok) {
                char message[2048] = {};
                glGetShaderInfoLog(shader, sizeof(message) - 1, nullptr, message);
                log::error("liquid glass: {} shader failed: {}", label, message);
                glDeleteShader(shader);
                return 0;
            }
            return shader;
        }

        GLuint buildProgram(char const* vertex, char const* fragment, char const* label) {
            GLuint vs = compileShader(GL_VERTEX_SHADER, vertex, label);
            GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragment, label);
            if (!vs || !fs) {
                if (vs) glDeleteShader(vs);
                if (fs) glDeleteShader(fs);
                return 0;
            }
            GLuint program = glCreateProgram();
            glAttachShader(program, vs);
            glAttachShader(program, fs);
            glBindAttribLocation(program, kCCVertexAttrib_Position, "a_position");
            glBindAttribLocation(program, kCCVertexAttrib_TexCoords, "a_texCoord");
            glLinkProgram(program);
            glDeleteShader(vs);
            glDeleteShader(fs);
            GLint ok = 0;
            glGetProgramiv(program, GL_LINK_STATUS, &ok);
            if (!ok) {
                char message[2048] = {};
                glGetProgramInfoLog(program, sizeof(message) - 1, nullptr, message);
                log::error("liquid glass: {} program failed to link: {}", label, message);
                glDeleteProgram(program);
                return 0;
            }
            return program;
        }

        bool ensurePrograms() {
            if (g_lensProgram && g_blurProgram) {
                if (glIsProgram(g_lensProgram) && glIsProgram(g_blurProgram)) {
                    return true;
                }
                g_lensProgram = 0;
                g_blurProgram = 0;
                g_programsFailed = false;
            }
            if (g_programsFailed) {
                return false;
            }
            g_blurProgram = buildProgram(BLUR_VERTEX, BLUR_FRAGMENT, "blur");
            g_lensProgram = buildProgram(LENS_VERTEX, LENS_FRAGMENT, "lens");
            if (!g_blurProgram || !g_lensProgram) {
                g_programsFailed = true;
                log::warn("after dav: liquid glass shaders failed to build, using the flat fallback");
                return false;
            }
            return true;
        }

        struct CachedTarget {
            CCRenderTexture* texture = nullptr;
            int width = 0;
            int height = 0;
        };

        CachedTarget g_snapshotTarget;
        CachedTarget g_blurTargetA;
        CachedTarget g_blurTargetB;

        bool targetAlive(CCRenderTexture* target) {
            return target && target->getSprite() && target->getSprite()->getTexture()
                && glIsTexture(target->getSprite()->getTexture()->getName());
        }

        CCRenderTexture* acquireTarget(CachedTarget& slot, int width, int height) {
            if (slot.texture && (slot.width != width || slot.height != height || !targetAlive(slot.texture))) {
                slot.texture->release();
                slot = CachedTarget();
            }
            if (!slot.texture) {
                auto* created = CCRenderTexture::create(width, height);
                if (!created) {
                    return nullptr;
                }
                created->retain();
                slot.texture = created;
                slot.width = width;
                slot.height = height;
            }
            return slot.texture;
        }

        bool blurPass(CCRenderTexture* target, CCTexture2D* source, float dirX, float dirY) {
            if (!target || !source || !target->getSprite() || !target->getSprite()->getTexture()) {
                return false;
            }
            auto* texture = target->getSprite()->getTexture();
            source->setAntiAliasTexParameters();
            target->begin();
            ccGLUseProgram(g_blurProgram);
            glUniform1i(glGetUniformLocation(g_blurProgram, "u_texture"), 0);
            glUniform2f(glGetUniformLocation(g_blurProgram, "u_direction"), dirX * BLUR_RADIUS, dirY * BLUR_RADIUS);
            glUniform2f(
                glGetUniformLocation(g_blurProgram, "u_resolution"),
                static_cast<float>(texture->getPixelsWide()),
                static_cast<float>(texture->getPixelsHigh())
            );
            ccGLBindTexture2D(source->getName());
            ccGLBlendFunc(GL_ONE, GL_ZERO);
            ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position | kCCVertexAttribFlag_TexCoords);
            GLfloat const quad[8] = { -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f };
            GLfloat const uvs[8] = { 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 1.f };
            glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, quad);
            glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, 0, uvs);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            target->end();
            texture->setAntiAliasTexParameters();
            return true;
        }

        void keepBackdrop(CCRenderTexture* texture) {
            if (texture) {
                texture->retain();
            }
            if (g_backdrop) {
                g_backdrop->release();
            }
            g_backdrop = texture;
        }

        void captureBackdrop(CCNode* hidden, bool force = false) {
            if (!force && !getUIGlass()) {
                return;
            }
            auto* scene = CCDirector::get()->getRunningScene();
            if (!scene || typeinfo_cast<CCTransitionScene*>(scene) || !ensurePrograms()) {
                return;
            }
            auto win = CCDirector::get()->getWinSize();
            if (win.width < 8.f || win.height < 8.f) {
                return;
            }
            bool wasVisible = hidden && hidden->isVisible();
            if (hidden) {
                hidden->setVisible(false);
            }
            auto* snapshot = acquireTarget(g_snapshotTarget, static_cast<int>(win.width), static_cast<int>(win.height));
            if (snapshot) {
                fps::suspend(true);
                snapshot->beginWithClear(0.08f, 0.08f, 0.10f, 1.f);
                scene->visit();
                snapshot->end();
                fps::suspend(false);
            }
            if (hidden) {
                hidden->setVisible(wasVisible);
            }
            if (!snapshot) {
                return;
            }
            int const width = static_cast<int>(std::max(8.f, win.width * DOWNSCALE));
            int const height = static_cast<int>(std::max(8.f, win.height * DOWNSCALE));
            auto* blurA = acquireTarget(g_blurTargetA, width, height);
            auto* blurB = acquireTarget(g_blurTargetB, width, height);
            if (!blurA || !blurB || !snapshot->getSprite() || !snapshot->getSprite()->getTexture()) {
                return;
            }
            CCTexture2D* source = snapshot->getSprite()->getTexture();
            for (int pass = 0; pass < BLUR_ITERATIONS; ++pass) {
                if (!blurPass(blurA, source, 1.f, 0.f)) {
                    return;
                }
                if (!blurPass(blurB, blurA->getSprite()->getTexture(), 0.f, 1.f)) {
                    return;
                }
                source = blurB->getSprite()->getTexture();
            }
            keepBackdrop(blurB);
        }

        bool ready() {
            return g_backdrop && g_backdrop->getSprite() && g_backdrop->getSprite()->getTexture()
                && glIsTexture(g_backdrop->getSprite()->getTexture()->getName()) && ensurePrograms();
        }

        CCPoint g_pressPoint;
        float g_press = 0.f;
        float g_pressVelocity = 0.f;
        float g_pressTarget = 0.f;
        float g_pressedArea = 1e30f;
        float g_pressedAreaNext = 1e30f;

        bool isControl(float w, float h) {
            return std::min(w, h) <= 64.f && w <= h * 6.f && h <= w * 6.f;
        }

        CCPoint g_mouse = CCPoint(-1e6f, -1e6f);
        float g_lightX = 0.f;
        float g_lightY = 1.f;
        float g_light = 0.5f;
        float g_liveTimer = 0.f;

        void steerLight(CCPoint mouse, CCPoint center, float dt) {
            g_mouse = mouse;
            float dx = mouse.x - center.x;
            float dy = mouse.y - center.y;
            float length = std::sqrt(dx * dx + dy * dy);
            if (length < 1.f) {
                return;
            }
            float ease = 1.f - std::exp(-6.f * dt);
            g_lightX += (dx / length - g_lightX) * ease;
            g_lightY += (dy / length - g_lightY) * ease;
            g_light = std::atan2(g_lightY, g_lightX) - 1.5707963f;
        }

        void pressAt(CCPoint worldPoint) {
            g_pressPoint = worldPoint;
            g_pressTarget = 1.f;
        }

        void release() {
            g_pressTarget = 0.f;
        }

        void step(float dt) {
            g_pressedArea = g_pressedAreaNext;
            g_pressedAreaNext = 1e30f;
            constexpr float STIFFNESS = 420.f;
            constexpr float DAMPING = 18.f;
            g_pressVelocity += ((g_pressTarget - g_press) * STIFFNESS - g_pressVelocity * DAMPING) * dt;
            g_press += g_pressVelocity * dt;
            if (g_pressTarget == 0.f && std::abs(g_press) < 0.001f && std::abs(g_pressVelocity) < 0.01f) {
                g_press = 0.f;
                g_pressVelocity = 0.f;
            }
        }

        struct Shape {
            CCRect rect;
            float radius;
            ccColor4F tint;
            float rim;
            float lift;
            float floor;
        };

        class Batch : public CCNode {
        public:
            std::vector<Shape> shapes;

            static Batch* create() {
                auto* batch = new Batch();
                if (batch->init()) {
                    batch->autorelease();
                    return batch;
                }
                delete batch;
                return nullptr;
            }

            void draw() override {
                if (shapes.empty() || !ready()) {
                    return;
                }
                GLuint const program = g_lensProgram;
                ccGLUseProgram(program);
                kmMat4 projection;
                kmMat4 modelView;
                kmMat4 mvp;
                kmGLGetMatrix(KM_GL_PROJECTION, &projection);
                kmGLGetMatrix(KM_GL_MODELVIEW, &modelView);
                kmMat4Multiply(&mvp, &projection, &modelView);
                glUniformMatrix4fv(glGetUniformLocation(program, "u_mvp"), 1, GL_FALSE, mvp.mat);
                glUniform1i(glGetUniformLocation(program, "u_texture"), 0);
                auto transform = nodeToWorldTransform();
                float worldScale = std::sqrt(transform.a * transform.a + transform.b * transform.b);
                float pixel = worldScale * CCDirector::get()->getOpenGLView()->getScaleX();
                GLint const origin = glGetUniformLocation(program, "u_origin");
                GLint const size = glGetUniformLocation(program, "u_size");
                GLint const radius = glGetUniformLocation(program, "u_radius");
                GLint const tint = glGetUniformLocation(program, "u_tint");
                GLint const look = glGetUniformLocation(program, "u_look");
                GLint const floorColor = glGetUniformLocation(program, "u_floorColor");
                GLint const floorAmount = glGetUniformLocation(program, "u_floor");
                ccColor3B const surfaceColor = getUISurfaceColor();
                glUniform3f(floorColor, surfaceColor.r / 255.f, surfaceColor.g / 255.f, surfaceColor.b / 255.f);
                glUniform1f(glGetUniformLocation(program, "u_pixel"), std::max(pixel, 0.1f));
                auto win = CCDirector::get()->getWinSize();
                glUniform2f(glGetUniformLocation(program, "u_uvPerLocal"), worldScale / win.width, worldScale / win.height);
                glUniform1f(glGetUniformLocation(program, "u_adapt"), lightSurface() ? -1.f : 1.f);
                glUniform1f(glGetUniformLocation(program, "u_light"), g_light);
                ccGLBindTexture2D(g_backdrop->getSprite()->getTexture()->getName());
                ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position);
                bool const pressing = std::abs(g_press) > 0.002f;
                CCRect container;
                bool inContainer = false;
                CCPoint localPress = CCPointZero;
                if (pressing) {
                    localPress = CCPointApplyAffineTransform(g_pressPoint, worldToNodeTransform());
                    for (auto const& shape : shapes) {
                        if (!isControl(shape.rect.size.width, shape.rect.size.height) && std::min(shape.rect.size.width, shape.rect.size.height) <= 64.f
                            && shape.rect.containsPoint(localPress)) {
                            container = shape.rect;
                            inContainer = true;
                        }
                    }
                }
                for (auto const& shape : shapes) {
                    float x = shape.rect.origin.x;
                    float y = shape.rect.origin.y;
                    float w = shape.rect.size.width;
                    float h = shape.rect.size.height;
                    float lift = shape.lift;
                    float rim = shape.rim;
                    if (isControl(w, h) && CCRectApplyAffineTransform(shape.rect, transform).containsPoint(g_mouse)) {
                        lift += 0.045f;
                        rim = std::min(rim + 0.12f, 0.5f);
                    }
                    if (pressing && isControl(w, h)) {
                        auto world = CCRectApplyAffineTransform(shape.rect, transform);
                        float area = world.size.width * world.size.height;
                        if (world.containsPoint(g_pressPoint)) {
                            g_pressedAreaNext = std::min(g_pressedAreaNext, area);
                            if (area <= g_pressedArea * 1.01f) {
                                float grow = w * 0.10f * g_press;
                                float squash = h * 0.08f * g_press;
                                x -= grow * 0.5f;
                                w += grow;
                                y += squash * 0.5f;
                                h -= squash;
                                lift += 0.07f * g_press;
                            }
                        }
                        else if (inContainer && g_pressedArea > 1e29f && container.containsPoint(CCPoint(shape.rect.getMidX(), shape.rect.getMidY()))) {
                            float pull = std::clamp((localPress.x - shape.rect.getMidX()) * 0.08f, -12.f, 12.f) * g_press;
                            float stretch = std::abs(pull) * 0.8f;
                            x += pull - stretch * (pull > 0.f ? 0.f : 1.f);
                            w += stretch;
                            float squash = h * 0.05f * std::abs(g_press);
                            y += squash * 0.5f;
                            h -= squash;
                            lift += 0.04f * g_press;
                        }
                    }
                    glUniform2f(origin, x, y);
                    glUniform2f(size, w, h);
                    glUniform1f(radius, std::clamp(shape.radius, 1.f, std::min(w, h) * 0.5f));
                    glUniform4f(tint, shape.tint.r, shape.tint.g, shape.tint.b, shape.tint.a);
                    glUniform1f(floorAmount, std::clamp(shape.floor, 0.f, 1.f));
                    glUniform2f(look, rim, lift);
                    GLfloat const quad[8] = { x, y, x + w, y, x, y + h, x + w, y + h };
                    glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, quad);
                    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                }
#if !defined(GEODE_IS_MACOS) && !defined(GEODE_IS_IOS)
                CC_INCREMENT_GL_DRAWS(1);
#endif
            }
        };

        Batch* batchFor(CCDrawNode* node) {
            if (auto* existing = typeinfo_cast<Batch*>(node->getChildByTag(BATCH_TAG))) {
                return existing;
            }
            auto* batch = Batch::create();
            if (batch) {
                node->addChild(batch, -1, BATCH_TAG);
            }
            return batch;
        }

        void clear(CCDrawNode* node) {
            if (!node) {
                return;
            }
            node->clear();
            if (auto* batch = typeinfo_cast<Batch*>(node->getChildByTag(BATCH_TAG))) {
                batch->shapes.clear();
            }
        }
    }

    void drawGlassFallback(CCDrawNode* node, CCRect const& rect, float radius, ccColor4F fill, ccColor4F border, float borderWidth) {
        float const x = rect.origin.x;
        float const y = rect.origin.y;
        float const w = rect.size.width;
        float const h = rect.size.height;
        float const minSide = std::min(w, h);
        float const r = std::clamp(std::max(radius, minSide * 0.34f), 0.f, minSide * 0.5f);
        ccColor4F const none = { 0.f, 0.f, 0.f, 0.f };
        float const weight = std::clamp(fill.a * 6.f, 0.55f, 1.f);

        drawCurvedRectFlat(node, rect, r, fill, none, 0.f);
        if (minSide >= 16.f) {
            drawCurvedRectFlat(node, CCRect(x + 1.5f, y + 1.5f, w - 3.f, h * 0.46f), std::max(r - 1.5f, 0.f), { 0.f, 0.f, 0.f, 0.10f * weight }, none, 0.f);
            node->drawSegment(
                CCPoint(x + r * 0.9f, y + h - 0.9f),
                CCPoint(x + w - r * 0.9f, y + h - 0.9f),
                1.4f,
                { 1.f, 1.f, 1.f, 0.34f * weight }
            );
            float const bands[3] = { 0.52f, 0.30f, 0.13f };
            for (float band : bands) {
                float bandHeight = h * band;
                drawCurvedRectFlat(
                    node,
                    CCRect(x + 1.5f, y + h - 1.5f - bandHeight, w - 3.f, bandHeight),
                    std::min(std::max(r - 1.5f, 0.f), bandHeight * 0.5f),
                    { 1.f, 1.f, 1.f, 0.055f * weight },
                    none,
                    0.f
                );
            }
        }
        float const rimAlpha = std::clamp(border.a * 1.15f + 0.10f, 0.20f, 0.85f);
        ccColor4F rim = { border.r * 0.45f + 0.55f, border.g * 0.45f + 0.55f, border.b * 0.45f + 0.55f, rimAlpha };
        drawCurvedRectFlat(node, rect, r, none, rim, std::max(borderWidth, 1.f));
        if (minSide >= 24.f) {
            drawCurvedRectFlat(node, CCRect(x + 2.4f, y + 2.4f, w - 4.8f, h - 4.8f), std::max(r - 2.4f, 0.f), none, { 1.f, 1.f, 1.f, 0.06f }, 1.f);
        }
        if (w >= 40.f && h >= 20.f) {
            node->drawSegment(CCPoint(x + r * 0.9f, y + h - 1.4f), CCPoint(x + w * 0.55f, y + h - 1.4f), 0.7f, { 1.f, 1.f, 1.f, 0.30f * weight });
            auto edge = secondaryColor();
            node->drawSegment(
                CCPoint(x + w * 0.52f, y + 1.4f),
                CCPoint(x + w - r * 0.9f, y + 1.4f),
                0.7f,
                { edge.r / 255.f, edge.g / 255.f, edge.b / 255.f, 0.28f * weight }
            );
        }
    }

    void drawCurvedRect(CCDrawNode* node, CCRect const& rect, float radius, ccColor4F fill, ccColor4F border, float borderWidth, float floorAmount = -1.f) {
        if (fill.a <= 0.001f || fill.a > 0.97f || (border.a <= 0.001f && fill.a <= 0.08f)) {
            drawCurvedRectFlat(node, rect, radius, fill, border, borderWidth);
            return;
        }
        if (!getUIGlass() || !glass::ensurePrograms()) {
            drawCurvedRectFlat(node, rect, radius, fill, border, borderWidth);
            return;
        }
        float const minSide = std::min(rect.size.width, rect.size.height);
        bool const control = minSide <= 64.f;
        glass::Shape shape;
        shape.rect = rect;
        shape.radius = control ? minSide * 0.5f : std::max(radius, 22.f);
        shape.floor = floorAmount >= 0.f ? std::clamp(floorAmount, 0.f, 1.f) : (control ? 0.88f : 0.f);
        ccColor3B const accent = accentColor();
        float const accentMix = 0.28f;
        shape.tint = {
            (fill.r + (accent.r - fill.r) * accentMix) / 255.f,
            (fill.g + (accent.g - fill.g) * accentMix) / 255.f,
            (fill.b + (accent.b - fill.b) * accentMix) / 255.f,
            std::clamp(fill.a * (control ? 1.35f : 1.1f), 0.03f, 0.94f)
        };
        shape.rim = std::clamp(border.a * 0.9f + (control ? 0.08f : 0.f), 0.05f, 0.4f);
        shape.lift = control ? 0.03f : 0.f;
        if (auto* batch = glass::batchFor(node)) {
            batch->shapes.push_back(shape);
        }
    }

    void drawLauncherGlass(CCDrawNode* node, CCRect const& rect, bool live, float opacity, ccColor3B const& accent) {
        if (!node) {
            return;
        }
        glass::clear(node);
        float const radius = std::min(rect.size.width, rect.size.height) * 0.5f;
        if (live && glass::ensurePrograms()) {
            glass::Shape shape;
            shape.rect = rect;
            shape.radius = radius;
            shape.floor = 0.f;
            shape.tint = { accent.r / 255.f, accent.g / 255.f, accent.b / 255.f, 0.16f * opacity };
            shape.rim = 0.34f * opacity;
            shape.lift = 0.045f * opacity;
            if (auto* batch = glass::batchFor(node)) {
                batch->shapes.push_back(shape);
            }
        }
        else {
            drawGlassFallback(node, rect, radius, color4(accent, static_cast<int>(46 * opacity)), color4(255, 255, 255, static_cast<int>(120 * opacity)), 1.5f);
        }
        node->drawCircle(rect.origin + CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f), radius - 0.6f,
            color4(0, 0, 0, 0), 1.2f, color4(255, 255, 255, static_cast<int>(105 * opacity)), 48);
    }

    CCRect customAddRect() {
        return CCRect(CONTENT_RIGHT - 22.f - 104.f, STAGE_META_Y - 15.f, 104.f, 30.f);
    }

    CCRect customRemoveRect() {
        return CCRect(CONTENT_RIGHT - 22.f - 104.f - 8.f - 88.f, STAGE_META_Y - 15.f, 88.f, 30.f);
    }

    CCRect stageKeyRect() {
        return CCRect(CONTENT_RIGHT - 22.f - 104.f - 8.f - 88.f - 8.f - 110.f, STAGE_META_Y - 15.f, 110.f, 30.f);
    }

    float tickRowY(int row) {
        return row == 0 ? STAGE_TIMING_ALL_Y : (row == 1 ? STAGE_TIMING_WAVE_Y : STAGE_TIMING_ORB_Y);
    }

    CCRect orbCardRect() {
        return CCRect(LOG_X + 12.f, STAGE_TIMING_ORB_Y - 19.f, CONTENT_WIDTH - 24.f, 38.f);
    }

    CCRect orbSwitchRect() {
        return CCRect(LOG_X + 22.f, STAGE_TIMING_ORB_Y - 9.f, 34.f, 18.f);
    }

    CCRect orbToggleHitRect() {
        return CCRect(LOG_X + 16.f, STAGE_TIMING_ORB_Y - 17.f, 106.f, 34.f);
    }

    CCRect tickButtonRect(int row, int which) {
        return CCRect(TICK_BTN_X[which], tickRowY(row) - TICK_BTN_H * 0.5f, TICK_BTN_W, TICK_BTN_H);
    }

    CCRect tickValueRect(int row) {
        return CCRect(TICK_VALUE_X, tickRowY(row) - TICK_BTN_H * 0.5f, TICK_VALUE_W, TICK_BTN_H);
    }

    CCRect tickSliderRect(int row) {
        return CCRect(STAGE_BAR_X - 10.f, tickRowY(row) - 15.f, STAGE_BAR_WIDTH + 20.f, 30.f);
    }

    CCRect stageSlotRect(int index) {
        return CCRect(
            STAGE_TRACK_X + STAGE_TRACK_PADDING + static_cast<float>(index) * (stageSlotWidth() + STAGE_TRACK_GAP),
            STAGE_TRACK_Y,
            stageSlotWidth(),
            STAGE_TRACK_HEIGHT
        );
    }

    CCRect stageCellRect(int index) {
        auto slot = stageSlotRect(index);
        return CCRect(
            slot.getMinX(),
            STAGE_TRACK_Y + (STAGE_TRACK_HEIGHT - STAGE_CELL_HEIGHT) * 0.5f,
            slot.size.width,
            STAGE_CELL_HEIGHT
        );
    }

    CCRect chipRect(int index) {
        return CCRect(CHIP_X + static_cast<float>(index) * (CHIP_WIDTH + CHIP_GAP), CHIP_Y, CHIP_WIDTH, CHIP_HEIGHT);
    }

    char const* chipName(int index) {
        static char const* names[CHIP_COUNT] = { "console", "wave", "path" };
        if (index < 0 || index >= CHIP_COUNT) {
            return "";
        }
        return names[index];
    }

    CCRect tabSlotRect(int index) {
        return CCRect(
            TAB_ITEM_X,
            TAB_TOP - static_cast<float>(index + 1) * TAB_PITCH + (TAB_PITCH - TAB_ITEM_H) * 0.5f,
            TAB_ITEM_W,
            TAB_ITEM_H
        );
    }

    char const* tabName(int index) {
        static char const* names[TAB_COUNT] = { "log", "stage", "settings", "modes", "spam", "fps" };
        if (index < 0 || index >= TAB_COUNT) {
            return "";
        }
        return names[index];
    }


    constexpr int SPAM_CHIP_COUNT = 4;
    constexpr int SPAM_STEP_COUNT = 4;
    constexpr float SPAM_INNER_X = CONTENT_X + 16.f;
    constexpr float SPAM_INNER_W = CONTENT_WIDTH - 32.f;
    constexpr float SPAM_COL_GAP = 10.f;
    constexpr float SPAM_COL_W = (SPAM_INNER_W - SPAM_COL_GAP * 3.f) / 4.f;
    constexpr float SPAM_CHIP_Y = 284.f;
    constexpr float SPAM_CHIP_H = 30.f;
    constexpr float SPAM_STEP_Y = 240.f;
    constexpr float SPAM_STEP_H = 32.f;
    constexpr float SPAM_HINT_Y = 226.f;
    constexpr float SPAM_TILE_H = 64.f;
    constexpr float SPAM_TILE_Y[2] = { 148.f, 80.f };

    float spamColX(int column) {
        return SPAM_INNER_X + static_cast<float>(column) * (SPAM_COL_W + SPAM_COL_GAP);
    }
    CCRect spamChipRect(int index) { return CCRect(spamColX(index), SPAM_CHIP_Y, SPAM_COL_W, SPAM_CHIP_H); }
    CCRect spamStepCellRect(int index) { return CCRect(spamColX(index), SPAM_STEP_Y, SPAM_COL_W, SPAM_STEP_H); }
    CCRect spamStepBtnRect(int index, bool plus) {
        auto cell = spamStepCellRect(index);
        return CCRect(plus ? cell.getMaxX() - 34.f : cell.getMinX() + 4.f, cell.getMinY() + 3.f, 30.f, SPAM_STEP_H - 6.f);
    }
    CCRect spamTileRect(int index) { return CCRect(spamColX(index % 4), SPAM_TILE_Y[index / 4], SPAM_COL_W, SPAM_TILE_H); }
    CCRect spamTileBtnRect(int index, bool plus) {
        auto tile = spamTileRect(index);
        return CCRect(plus ? tile.getMaxX() - 40.f : tile.getMinX() + 6.f, tile.getMinY() + 6.f, 34.f, 24.f);
    }

    constexpr int FPS_CHIP_COUNT = 4;
    constexpr int FPS_PRESET_COUNT = 8;
    constexpr int FPS_PRESETS[FPS_PRESET_COUNT] = { 20, 30, 40, 50, 60, 70, 80, 100 };
    constexpr float FPS_DESC_Y = 269.f;
    constexpr float FPS_RES_Y = 204.f;
    constexpr float FPS_RES_H = 32.f;
    constexpr float FPS_PRESET_ROW0_Y = 164.f;
    constexpr float FPS_PRESET_ROW1_Y = 126.f;
    constexpr float FPS_PRESET_H = 30.f;
    constexpr float FPS_HINT_Y = 107.f;
    constexpr float FPS_TIP_Y = 115.f;
    constexpr float FPS_SWITCH_Y = 82.f;
    constexpr float FPS_SWITCH_H = 24.f;
    constexpr int SIMPLE_OPT_COUNT = afterflow::simple::OPT_COUNT;
    constexpr float SIMPLE_TOP_Y = 284.f;
    constexpr float SIMPLE_TOP_H = 30.f;
    constexpr float SIMPLE_ROW_Y[3] = { 242.f, 208.f, 174.f };
    constexpr float SIMPLE_ROW_H = 30.f;
    constexpr float SIMPLE_INFO_Y[3] = { 158.f, 140.f, 122.f };

    CCRect fpsChipRect(int index) { return spamChipRect(index); }
    CCRect fpsResRect() { return CCRect(spamColX(0), FPS_RES_Y, SPAM_COL_W * 2.f + SPAM_COL_GAP, FPS_RES_H); }
    CCRect fpsResBtnRect(bool plus) {
        auto cell = fpsResRect();
        return CCRect(plus ? cell.getMaxX() - 34.f : cell.getMinX() + 4.f, cell.getMinY() + 3.f, 30.f, FPS_RES_H - 6.f);
    }
    CCRect fpsSwitchRect(int index) {
        return CCRect(spamColX(index * 2), FPS_SWITCH_Y, SPAM_COL_W * 2.f + SPAM_COL_GAP, FPS_SWITCH_H);
    }
    CCRect simpleMasterRect() { return CCRect(spamColX(0), SIMPLE_TOP_Y, SPAM_COL_W * 2.f + SPAM_COL_GAP, SIMPLE_TOP_H); }
    CCRect simpleBulkRect(int which) { return CCRect(spamColX(2 + which), SIMPLE_TOP_Y, SPAM_COL_W, SIMPLE_TOP_H); }
    CCRect simpleOptRect(int index) { return CCRect(spamColX(index % 4), SIMPLE_ROW_Y[index / 4], SPAM_COL_W, SIMPLE_ROW_H); }
    CCRect fpsPresetRect(int index) {
        return CCRect(spamColX(index % 4), index < 4 ? FPS_PRESET_ROW0_Y : FPS_PRESET_ROW1_Y, SPAM_COL_W, FPS_PRESET_H);
    }

    constexpr float MODE_TICK_TILE_W = 150.f;
    constexpr float MODE_TICK_TILE_H = 100.f;
    constexpr float MODE_TICK_TILE_GAP = 10.f;
    constexpr float MODE_TICK_ROW_TOP = 290.f;
    constexpr float MODE_TICKS_HINT_Y = 308.f;

    CCRect modeTickCellRect(int index) {
        int const column = index % 4;
        int const row = index / 4;
        float const totalWidth = MODE_TICK_TILE_W * 4.f + MODE_TICK_TILE_GAP * 3.f;
        float const startX = CONTENT_X + (CONTENT_WIDTH - totalWidth) * 0.5f;
        return CCRect(
            startX + static_cast<float>(column) * (MODE_TICK_TILE_W + MODE_TICK_TILE_GAP),
            MODE_TICK_ROW_TOP - static_cast<float>(row) * (MODE_TICK_TILE_H + MODE_TICK_TILE_GAP) - MODE_TICK_TILE_H,
            MODE_TICK_TILE_W,
            MODE_TICK_TILE_H
        );
    }

    CCRect modeTickStepRect(int index, int which) {
        auto cell = modeTickCellRect(index);
        float const boxW = 42.f;
        float const boxH = 20.f;
        float const gapX = 16.f;
        float const totalWidth = boxW * 2.f + gapX;
        float const startX = cell.getMinX() + (cell.size.width - totalWidth) * 0.5f;
        float const x = startX + ((which % 2) == 0 ? 0.f : boxW + gapX);
        float const y = which < 2 ? cell.getMinY() + 30.f : cell.getMinY() + 6.f;
        return CCRect(x, y, boxW, boxH);
    }

    CCRect modeTickIconRect(int index) {
        auto cell = modeTickCellRect(index);
        return CCRect(cell.getMidX() - 9.f, cell.getMaxY() - 35.f, 18.f, 18.f);
    }

    CCRect modeTicksAutoRect() {
        return CCRect(CONTENT_RIGHT - 96.f, SETTINGS_HEADER_Y - 12.f, 96.f, 24.f);
    }

    CCRect logExpandRect() {
        return CCRect(LOG_EXPAND_X, COPY_Y, LOG_EXPAND_WIDTH, LOG_EXPAND_HEIGHT);
    }

    CCRect safeModeRect() {
        return CCRect(SAFE_MODE_X, COPY_Y - (SAFE_MODE_HEIGHT - COPY_HEIGHT) * 0.5f, SAFE_MODE_WIDTH, SAFE_MODE_HEIGHT);
    }

    CCRect logPaneRect() {
        return CCRect(LOG_X + 8.f, LOG_PANE_BOTTOM, LOG_WIDTH - 16.f, LOG_PANE_TOP - LOG_PANE_BOTTOM);
    }

    CCRect logViewCardRect() {
        return CCRect(LOG_VIEW_CARD_X, LOG_VIEW_CARD_Y, LOG_VIEW_CARD_WIDTH, LOG_VIEW_CARD_HEIGHT);
    }

    CCRect logViewCloseRect() {
        auto card = logViewCardRect();
        return CCRect(card.getMaxX() - 42.f, card.getMaxY() - 42.f, 28.f, 28.f);
    }

    CCRect logViewListRect() {
        auto card = logViewCardRect();
        return CCRect(card.getMinX() + 8.f, card.getMinY() + 10.f, card.size.width - 16.f, card.size.height - 78.f);
    }

    CCRect creditsRect() {
        return CCRect(CONTENT_RIGHT - 20.f - 68.f, SETTINGS_HEADER_Y - 14.f, 68.f, 28.f);
    }

    CCRect floatToggleRect() {
        return CCRect(CONTENT_RIGHT - 20.f - 68.f - 8.f - 96.f, SETTINGS_HEADER_Y - 14.f, 96.f, 28.f);
    }

    CCRect floatLookRect() {
        return CCRect(CONTENT_RIGHT - 20.f - 68.f - 8.f - 96.f - 8.f - 84.f, SETTINGS_HEADER_Y - 14.f, 84.f, 28.f);
    }

    CCRect clickSoundRect() {
        float const right = isMobileHost() ? floatLookRect().getMinX() : CONTENT_RIGHT - 20.f - 68.f;
        return CCRect(right - 8.f - 110.f, SETTINGS_HEADER_Y - 14.f, 110.f, 28.f);
    }

    CCRect soundLibraryRect() {
        return CCRect(clickSoundRect().getMinX() - 8.f - 78.f, SETTINGS_HEADER_Y - 14.f, 78.f, 28.f);
    }

    CCRect creditsCardRect() {
        return CCRect(
            (DECK_WIDTH - CREDITS_CARD_WIDTH) * 0.5f,
            (DECK_HEIGHT - CREDITS_CARD_HEIGHT) * 0.5f,
            CREDITS_CARD_WIDTH,
            CREDITS_CARD_HEIGHT
        );
    }

    CCRect creditsCloseRect() {
        auto card = creditsCardRect();
        return CCRect(card.getMaxX() - 46.f, card.getMaxY() - 46.f, 30.f, 30.f);
    }

    CCRect soundCardRect() {
        return CCRect(
            (DECK_WIDTH - SOUND_CARD_WIDTH) * 0.5f,
            (DECK_HEIGHT - SOUND_CARD_HEIGHT) * 0.5f,
            SOUND_CARD_WIDTH,
            SOUND_CARD_HEIGHT
        );
    }

    CCRect soundCloseRect() {
        auto card = soundCardRect();
        return CCRect(card.getMaxX() - 46.f, card.getMaxY() - 46.f, 30.f, 30.f);
    }

    CCRect soundBarRect() {
        auto card = soundCardRect();
        return CCRect(card.getMinX() + 96.f, card.getMaxY() - 131.f, 196.f, 14.f);
    }

    CCRect soundBarHitRect() {
        auto bar = soundBarRect();
        return CCRect(bar.getMinX() - 10.f, bar.getMinY() - 12.f, bar.size.width + 20.f, bar.size.height + 24.f);
    }

    CCRect soundMinusRect() {
        auto card = soundCardRect();
        return CCRect(card.getMaxX() - 82.f, card.getMaxY() - 138.f, 28.f, 28.f);
    }

    CCRect soundPlusRect() {
        auto card = soundCardRect();
        return CCRect(card.getMaxX() - 48.f, card.getMaxY() - 138.f, 28.f, 28.f);
    }

    CCRect soundReleaseRect() {
        auto card = soundCardRect();
        return CCRect(card.getMinX() + 20.f, card.getMinY() + 11.f, 150.f, 26.f);
    }

    CCPoint soundValueCenter() {
        auto card = soundCardRect();
        return CCPoint(card.getMinX() + 331.f, card.getMaxY() - 124.f);
    }

    CCRect soundTabRect(int set) {
        auto card = soundCardRect();
        float const half = (SOUND_CARD_WIDTH - 40.f) * 0.5f;
        return CCRect(card.getMinX() + 20.f + static_cast<float>(set) * half, card.getMaxY() - 186.f, half, 32.f);
    }

    CCRect soundCellRect(int index) {
        auto card = soundCardRect();
        float const cellWidth = (SOUND_CARD_WIDTH - 40.f - 8.f * static_cast<float>(SOUND_COLUMNS - 1)) / static_cast<float>(SOUND_COLUMNS);
        int const column = index % SOUND_COLUMNS;
        int const row = index / SOUND_COLUMNS;
        return CCRect(
            card.getMinX() + 20.f + static_cast<float>(column) * (cellWidth + 8.f),
            card.getMaxY() - 232.f - static_cast<float>(row) * 40.f,
            cellWidth,
            32.f
        );
    }

    CCRect configButtonRect(int index) {
        float const inner = CONTENT_WIDTH - 32.f;
        float const statusWidth = 190.f;
        float const width = (inner - statusWidth - 3.f * CONFIG_BUTTON_GAP) / 4.f;
        float const x = CONTENT_X + 16.f + static_cast<float>(index) * (width + CONFIG_BUTTON_GAP);
        return CCRect(x, CONFIG_BUTTON_Y - CONFIG_BUTTON_HEIGHT * 0.5f, width, CONFIG_BUTTON_HEIGHT);
    }

    CCRect swatchRect(int index) {
        int const column = index % THEMES_PER_ROW;
        int const row = index / THEMES_PER_ROW;
        float const centerX = SWATCH_X + static_cast<float>(column) * SWATCH_PITCH;
        float const centerY = SWATCH_Y - static_cast<float>(row) * SWATCH_ROW_PITCH;
        return CCRect(
            centerX - SWATCH_HIT * 0.5f,
            centerY - SWATCH_HIT * 0.5f,
            SWATCH_HIT,
            SWATCH_HIT
        );
    }

    CCRect settingsCellRect(int index) {
        float const innerWidth = CONTENT_WIDTH - 32.f;
        if (index == 0 || index == 3) {
            float const width = (innerWidth - SETTINGS_CELL_GAP) * 0.5f;
            float const x = CONTENT_X + 16.f + (index == 3 ? width + SETTINGS_CELL_GAP : 0.f);
            return CCRect(x, SETTINGS_ROW_Y[0] - 22.f, width, 44.f);
        }
        int const column = index - 1;
        return CCRect(
            CONTENT_X + 16.f + static_cast<float>(column) * (SETTINGS_CELL_WIDTH + SETTINGS_CELL_GAP),
            SETTINGS_ROW_Y[1] - 22.f,
            SETTINGS_CELL_WIDTH,
            44.f
        );
    }

    CCRect settingsStepRect(int cell, bool plus) {
        auto rect = settingsCellRect(cell);
        float const size = 26.f;
        float const right = rect.getMaxX() - 14.f;
        float x = plus ? right - size : right - size * 2.f - 8.f;
        return CCRect(x, rect.getMidY() - size * 0.5f, size, size);
    }

    char const* stageName(int index) {
        static char const* names[STAGE_TABLE_SIZE] = {
            "tight", "quick", "steady", "flow", "deep", "wide", "max", "ultra", "raw",
        };
        if (index < 0 || index >= STAGE_TABLE_SIZE) {
            return "unknown";
        }
        return names[index];
    }

    char const* stageLabelAt(int index) {
        if (index >= 0 && index < STAGE_TABLE_SIZE) {
            return stageName(index);
        }
        static char const* customNames[CUSTOM_STAGE_LIMIT] = { "c1", "c2", "c3", "c4" };
        loadCustomStages();
        int custom = index - STAGE_TABLE_SIZE;
        if (custom >= 0 && custom < static_cast<int>(g_customStages.size()) && custom < CUSTOM_STAGE_LIMIT) {
            return customNames[custom];
        }
        return "?";
    }

    std::string stageTitleAt(int index) {
        if (index >= STAGE_TABLE_SIZE) {
            return fmt::format("custom {}", index - STAGE_TABLE_SIZE + 1);
        }
        return stageLabelAt(index);
    }

    std::string stageKeySetting(int stageIndex) {
        if (stageIndex >= 0 && stageIndex < STAGE_TABLE_SIZE) {
            return fmt::format("keybind-stage-{}", stageName(stageIndex));
        }
        int customIndex = stageIndex - STAGE_TABLE_SIZE;
        if (customIndex >= 0 && customIndex < CUSTOM_STAGE_LIMIT) {
            return fmt::format("keybind-stage-c{}", customIndex + 1);
        }
        return {};
    }

    std::string stageKeyText(int stageIndex) {
        auto settingName = stageKeySetting(stageIndex);
        if (settingName.empty()) {
            return "unbound";
        }
        return lowercaseText(keybindList(settingName));
    }

    bool keybindOnSetting(std::string_view settingName, Keybind const& candidate) {
        auto keybinds = Mod::get()->getSettingValue<std::vector<Keybind>>(settingName);
        for (auto const& keybind : keybinds) {
            if (keybind == candidate) {
                return true;
            }
        }
        return false;
    }

    std::string keybindOwnerName(Keybind const& candidate, std::string const& ignoredSetting) {
        if (ignoredSetting != KEYBIND_STAGE && keybindOnSetting(KEYBIND_STAGE, candidate)) {
            return "cycle stages";
        }
        if (ignoredSetting != KEYBIND_TERMINAL && keybindOnSetting(KEYBIND_TERMINAL, candidate)) {
            return "control panel";
        }
        constexpr std::pair<char const*, char const*> extraKeybinds[] = {
            { KEYBIND_CLICK_P1, "player 1 click" },
            { KEYBIND_CLICK_P2, "player 2 click" },
            { KEYBIND_STAGE_PREV, "previous stage" },
            { KEYBIND_CLICK_SOUND, "toggle click sound" },
            { KEYBIND_PERF_PROTECTION, "toggle performance protection" },
            { KEYBIND_SPAM, "toggle spam assist" },
        };
        for (auto const& [settingName, ownerName] : extraKeybinds) {
            if (ignoredSetting != settingName && keybindOnSetting(settingName, candidate)) {
                return ownerName;
            }
        }
        for (int stageIndex = 0; stageIndex < STAGE_TABLE_SIZE + CUSTOM_STAGE_LIMIT; ++stageIndex) {
            auto settingName = stageKeySetting(stageIndex);
            if (settingName.empty() || settingName == ignoredSetting) {
                continue;
            }
            if (keybindOnSetting(settingName, candidate)) {
                return fmt::format("stage: {}", stageTitleAt(stageIndex));
            }
        }
        return {};
    }

    void fitLabelToWidth(CCLabelBMFont* label, float maxWidth) {
        if (!label || maxWidth <= 0.f) {
            return;
        }
        float width = label->getContentSize().width * label->getScale();
        if (width > maxWidth && width > 0.f) {
            label->setScale(label->getScale() * maxWidth / width);
        }
    }
    void spamSetText(CCLabelBMFont* label, std::string const& text, float baseScale, float maxWidth) {
        if (!label) {
            return;
        }
        std::string const shown = loc(text);
        if (shown == label->getString()) {
            return;
        }
        label->setString(shown.c_str());
        label->setScale(baseScale * getUIFontScale());
        fitLabelToWidth(label, maxWidth);
    }
    CCNode* makeDeckButton(CCNode* parent, CCRect const& rect, std::string const& text, bool isFilled, bool useDisplayFont, float fontScale, bool isTinted = false) {
        auto* button = CCNode::create();
        button->setContentSize(CCSize(rect.size.width, rect.size.height));
        button->setAnchorPoint(CCPoint(0.5f, 0.5f));
        button->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));

        ccColor4F transparent = color4(0, 0, 0, 0);
        auto* background = makeDrawNode();
        float radius = std::min(rect.size.height * 0.25f, 7.f);
        if (isFilled) {
            drawCurvedRect(background, CCRect(0.f, 0.f, rect.size.width, rect.size.height), radius, color4(accentColor(), 238), panelTint(44), 1.f);
        }
        else if (isTinted) {
            drawCurvedRect(background, CCRect(0.f, 0.f, rect.size.width, rect.size.height), radius, color4(accentColor(), 18), color4(accentColor(), 112), 1.f);
        }
        else {
            drawCurvedRect(background, CCRect(0.f, 0.f, rect.size.width, rect.size.height), radius, panelTint(6), panelTint(20), 1.f);
        }
        button->addChild(background);

        ccColor3B labelTint = softTextColor();
        if (isFilled) {
            labelTint = secondaryColor();
        }
        else if (isTinted) {
            labelTint = lightSurface() ? accentColor() : secondaryColor();
        }
        if (auto* label = makeLabel(text, useDisplayFont, fontScale, labelTint)) {
            fitLabelToWidth(label, rect.size.width - 10.f);
            float const labelHeight = label->getContentSize().height * label->getScale();
            float const maxHeight = rect.size.height - 6.f;
            if (labelHeight > maxHeight && labelHeight > 0.f) {
                label->setScale(label->getScale() * maxHeight / labelHeight);
            }
            label->setPosition(CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f));
            button->addChild(label);
        }
        parent->addChild(button, 4);
        return button;
    }

    constexpr int HEADER_BACK_TAG = 77;

    void styleHeaderButton(CCNode* button, CCLabelBMFont* label, bool on) {
        if (!button) {
            return;
        }
        if (auto* back = typeinfo_cast<CCDrawNode*>(button->getChildByTag(HEADER_BACK_TAG))) {
            glass::clear(back);
            CCRect const local(0.f, 0.f, button->getContentSize().width, button->getContentSize().height);
            if (on) {
                drawCurvedRect(back, local, 12.f, color4(accentColor(), 56), color4(accentColor(), 210), 1.f);
            }
            else {
                drawCurvedRect(back, local, 12.f, panelTint(10), panelTint(30), 1.f);
            }
        }
        if (label) {
            label->setColor(on ? accentColor() : softTextColor());
        }
    }

    void styleSafeModeButton(CCNode* button, CCLabelBMFont* label, bool on) {
        if (!button) {
            return;
        }
        if (auto* back = typeinfo_cast<CCDrawNode*>(button->getChildByTag(HEADER_BACK_TAG))) {
            glass::clear(back);
            CCRect const local(0.f, 0.f, button->getContentSize().width, button->getContentSize().height);
            if (on) {
                drawCurvedRect(back, local, 14.f, color4(accentColor(), 120), color4(accentColor(), 255), 2.5f);
            }
            else {
                drawCurvedRect(back, local, 14.f, color4(warningColor(), 40), color4(warningColor(), 230), 2.f);
            }
        }
        if (label) {
            label->setColor(on ? accentColor() : warningColor());
        }
    }

    CCNode* makeToggleButton(CCNode* parent, CCRect const& rect, char const* text, CCLabelBMFont** labelOut, bool on) {
        auto* button = CCNode::create();
        button->setContentSize(CCSize(rect.size.width, rect.size.height));
        button->setAnchorPoint(CCPoint(0.5f, 0.5f));
        button->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
        auto* back = makeDrawNode();
        button->addChild(back, 0, HEADER_BACK_TAG);
        CCLabelBMFont* made = nullptr;
        if (auto* label = makeLabel(text, false, SETTINGS_BUTTON_SCALE, softTextColor())) {
            label->setPosition(CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f));
            fitLabelToWidth(label, rect.size.width - 14.f);
            button->addChild(label, 1);
            made = label;
            if (labelOut) {
                *labelOut = label;
            }
        }
        parent->addChild(button, 4);
        styleHeaderButton(button, made, on);
        return button;
    }

    CCNode* makeStepButton(CCNode* parent, CCRect const& rect, bool pointsForward) {
        auto* button = CCNode::create();
        button->setContentSize(CCSize(rect.size.width, rect.size.height));
        button->setAnchorPoint(CCPoint(0.5f, 0.5f));
        button->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));

        auto* background = makeDrawNode();

        float midX = rect.size.width * 0.5f;
        float midY = rect.size.height * 0.5f;
        drawCurvedRect(
            background,
            CCRect(0.f, 0.f, rect.size.width, rect.size.height),
            6.f,
            panelTint(6),
            panelTint(18),
            1.f
        );

        CCPoint top = CCPoint(pointsForward ? midX - 3.5f : midX + 3.5f, midY + 8.f);
        CCPoint tip = CCPoint(pointsForward ? midX + 4.5f : midX - 4.5f, midY);
        CCPoint bottom = CCPoint(pointsForward ? midX - 3.5f : midX + 3.5f, midY - 8.f);
        background->drawSegment(top, tip, 2.f, color4(softTextColor(), 245));
        background->drawSegment(tip, bottom, 2.f, color4(softTextColor(), 245));
        button->addChild(background);
        parent->addChild(button, 4);
        return button;
    }

    std::string singleLineLog(std::string text) {
        for (auto& character : text) {
            if (character == '\n' || character == '\r' || character == '\t') {
                character = ' ';
            }
        }
        constexpr size_t MAX_LENGTH = 30;
        if (text.size() > MAX_LENGTH) {
            text.resize(MAX_LENGTH - 3);
            text += "...";
        }
        return text;
    }

    std::string fitLogLine(CCLabelBMFont* label, std::string text, float maxWidth) {
        if (!label) {
            return text;
        }
        label->setString(text.c_str());
        if (label->getContentSize().width * label->getScale() <= maxWidth) {
            return text;
        }
        while (text.size() > 3) {
            text.pop_back();
            std::string candidate = text + "...";
            label->setString(candidate.c_str());
            if (label->getContentSize().width * label->getScale() <= maxWidth) {
                return candidate;
            }
        }
        label->setString("");
        return {};
    }

    void renderLogRows(
        CCLabelBMFont* const* labels,
        int rowCount,
        std::vector<std::string> const& logs,
        int scroll,
        float maxWidth,
        float baseScale,
        bool markLatest
    ) {
        int const newest = static_cast<int>(logs.size()) - 1 - scroll;
        for (int row = 0; row < rowCount; ++row) {
            auto* label = labels[row];
            if (!label) {
                continue;
            }
            int const entry = newest - (rowCount - 1 - row);
            if (entry < 0 || entry >= static_cast<int>(logs.size())) {
                label->setString("");
                continue;
            }
            std::string text = singleLineLog(logs[static_cast<size_t>(entry)]);
            bool const isLatest = markLatest && scroll <= 0 && row == rowCount - 1;
            text = (isLatest ? "> " : "  ") + text;
            fitLogLine(label, text, maxWidth);
            bool lowPriority = text.find("host os") != std::string::npos
                || text.find("loader") != std::string::npos
                || text.find("version check") != std::string::npos;
            label->setScale(isLatest ? baseScale : (lowPriority ? baseScale * 0.88f : baseScale * 0.97f));
            label->setColor(isLatest ? (lightSurface() ? accentColor() : secondaryColor()) : logTextColor());
            label->setOpacity(isLatest ? 255 : (lowPriority ? 150 : 232));
        }
    }

    void drawLogScrollbar(CCDrawNode* node, CCRect const& track, int total, int visible, float scroll) {
        if (!node || total <= visible || track.size.height <= 4.f) {
            return;
        }
        float const top = track.getMaxY();
        float const bottom = track.getMinY();
        float const height = top - bottom;
        float const thumbH = std::max(14.f, height * static_cast<float>(visible) / static_cast<float>(total));
        int const maxScroll = std::max(0, total - visible);
        float const progress = maxScroll > 0 ? std::clamp(scroll / static_cast<float>(maxScroll), 0.f, 1.f) : 0.f;
        float const thumbTop = top - (height - thumbH) * (1.f - progress);
        float const x = track.getMidX();
        node->drawSegment(CCPoint(x, bottom), CCPoint(x, top), 3.f, panelTint(20));
        node->drawSegment(CCPoint(x, thumbTop - thumbH), CCPoint(x, thumbTop), 3.f, color4(accentColor(), 150));
    }

    template <class T>
    T* findDescendant(CCNode* node) {
        if (!node) {
            return nullptr;
        }
        if (auto* match = childByType<T>(node)) {
            return match;
        }
        if (auto* children = node->getChildren()) {
            for (unsigned int index = 0; index < children->count(); ++index) {
                auto* child = static_cast<CCNode*>(children->objectAtIndex(index));
                if (!child) {
                    continue;
                }
                if (auto* match = findDescendant<T>(child)) {
                    return match;
                }
            }
        }
        return nullptr;
    }

    bool editorSceneActive(CCScene* scene) {
        if (!scene) {
            return false;
        }
        if (scene == g_currentScene) {
            return g_currentSceneIsEditor;
        }
        return findDescendant<LevelEditorLayer>(scene) != nullptr;
    }

    bool inEditor() {
        if (g_inEditor) {
            return true;
        }
        auto* manager = GameManager::get();
        if (manager && manager->m_playLayer) {
            return false;
        }
        return editorSceneActive(CCScene::get());
    }

    constexpr char const* TUTORIAL_DONE_KEY = "tutorial-done";
    constexpr float TUTORIAL_CARD_W = 540.f;

    constexpr int TF_NONE = -1;
    constexpr int TF_LOGO = 0;
    constexpr int TF_HEADER = 1;
    constexpr int TF_DISMISS = 2;
    constexpr int TF_TAB0 = 3;
    constexpr int TF_TAB1 = 4;
    constexpr int TF_TAB2 = 5;
    constexpr int TF_LOGPANE = 6;
    constexpr int TF_COPY = 7;
    constexpr int TF_STAGETRACK = 8;
    constexpr int TF_CUSTOM = 9;
    constexpr int TF_SLIDER = 10;
    constexpr int TF_SWATCHES = 11;
    constexpr int TF_CONFIG = 12;
    constexpr int TF_TAB3 = 13;
    constexpr int TF_TAB4 = 14;
    constexpr int TF_HELP = 15;
    constexpr int TF_LANG = 16;
    constexpr int TF_SIDEBAR = 17;
    constexpr int TF_TAB5 = 18;
    constexpr int TF_FOOTER = 19;
    constexpr int TF_FPSBOX = 20;
    constexpr int TF_SIMPLEBOX = 21;

    int tutorialTabFor(int kind) {
        if (kind >= TF_TAB0 && kind <= TF_TAB2) { return kind - TF_TAB0; }
        if (kind == TF_TAB3) { return 3; }
        if (kind == TF_TAB4) { return 4; }
        if (kind == TF_TAB5) { return 5; }
        return -1;
    }

    struct TutorialStep {
        std::string title;
        int tab;
        std::vector<std::string> lines;
        int cursor;
        bool tap;
        int focus;
        int cursor2;
    };

    std::vector<TutorialStep> tutorialSteps() {
        bool const mobile = isMobileHost();
        bool const es = uiSpanish();
        auto T = [es](char const* en, char const* sp) { return es ? std::string(sp) : std::string(en); };
        std::vector<TutorialStep> steps;
        steps.push_back({ T("welcome to after dav", "bienvenido a after dav"), -1, {
            T("after dav fixes your early clicks so they land", "after dav corrige tus clics adelantados para que"),
            T("accurately. this quick tour follows the menu on the", "caigan con precisión. este recorrido sigue el menú de la"),
            T("left, one section at a time. you can skip it now.", "izquierda, sección por sección. puedes saltarlo ahora."),
            T("new: simple mode in fps picks which particles and trails to remove.", "nuevo: el modo simple en fps elige qué partículas y trails quitar."),
        }, TF_NONE, false, TF_LOGO, TF_NONE });
        steps.push_back({ T("the side menu", "el menú lateral"), -1, {
            T("every section of after dav lives in the menu on the left.", "cada sección de after dav está en el menú de la izquierda."),
            T("tap a name to open it, or drag along the menu to switch.", "toca un nombre para abrirla, o arrastra por el menú para cambiar."),
            T("order: stage, modes, spam, fps, log and settings.", "orden: etapa, modos, spam, fps, registro y ajustes."),
            T("the tour goes through them in that same order.", "este recorrido las explica en ese mismo orden."),
        }, TF_NONE, false, TF_SIDEBAR, TF_NONE });
        steps.push_back({ T("quick buttons", "botones rápidos"), -1, {
            T("three buttons sit at the bottom of the side menu.", "tres botones están al fondo del menú lateral."),
            T("mini shrinks the panel into a small floating card.", "mini encoge el panel en una tarjeta flotante."),
            T("conf opens the full customization window.", "conf abre la ventana completa de personalización."),
            T("EN / ES switches the language of the whole panel.", "EN / ES cambia el idioma de todo el panel."),
        }, TF_NONE, false, TF_FOOTER, TF_NONE });
        steps.push_back({ T("the panel", "el panel"), -1, {
            T("the game pauses while this panel is open.", "el juego se pausa mientras este panel está abierto."),
            mobile ? T("close it any time with the x in the top right.", "ciérralo cuando quieras con la x de arriba a la derecha.")
                   : (es ? fmt::format("ciérralo con la x o con {}.", panelKey()) : fmt::format("close it with the x or {}.", panelKey())),
            T("the pill up top shows whether the buffer is on.", "la etiqueta de arriba indica si el buffer está activo."),
            T("? explains the section you are on.", "? explica la sección en la que estás."),
            T("tap the after dav logo any time to replay this tour.", "toca el logo de after dav para repetir este recorrido."),
        }, TF_DISMISS, false, TF_HEADER, TF_NONE });
        steps.push_back({ T("stage", "etapa"), -1, {
            T("a stage is how far after dav may delay a click to fix it.", "una etapa es cuánto puede retrasar after dav un clic para corregirlo."),
            T("the numbers are ticks: 4 ticks is one frame at 60 fps.", "los números son ticks: 4 ticks es un frame a 60 fps."),
            T("a higher stage can correct earlier clicks.", "una etapa más alta corrige clics más adelantados."),
            mobile ? T("tap a stage to switch to it.", "toca una etapa para cambiar a ella.")
                   : (es ? fmt::format("toca una etapa para cambiar, o pulsa {} para rotar.", stageKey()) : fmt::format("tap a stage to switch, or press {} to cycle.", stageKey())),
            T("the last stage is off, so your clicks are left untouched.", "la última etapa está apagada: tus clics no se tocan."),
        }, TF_TAB1, true, TF_STAGETRACK, TF_NONE });
        steps.push_back({ T("custom stages", "etapas personalizadas"), 1, {
            T("tap + custom to copy the selected stage (up to 4).", "toca + custom para copiar la etapa elegida (hasta 4)."),
            T("then drag the slider, tap the number and type, or use", "luego arrastra la barra, toca el número y escribe, o usa"),
            T("-5 / -1 / +1 / +5 to set the delay for all and wave.", "-5 / -1 / +1 / +5 para fijar el retraso de todos y de wave."),
            T("remove deletes the selected custom stage.", "quitar borra la etapa personalizada elegida."),
            T("going over 120 ticks may lag or work worse.", "pasar de 120 ticks puede dar lag o funcionar peor."),
        }, TF_CUSTOM, false, TF_CUSTOM, TF_SLIDER });
        steps.push_back({ T("modes", "modos"), 3, {
            T("ticks per mode lets each vehicle use its own delay.", "ticks por modo deja que cada vehículo use su propio retraso."),
            T("cube, ship, ball, ufo, wave, robot, spider and swing.", "cube, ship, ball, ufo, wave, robot, spider y swing."),
            T("auto means it follows the current stage.", "auto significa que sigue la etapa actual."),
            T("top row -5 / +5, bottom row - / +, tap a tile for auto.", "arriba -5 / +5, abajo - / +, toca un recuadro para auto."),
        }, TF_NONE, false, TF_TAB3, TF_NONE });
        TutorialStep spamStep{ T("spam assist", "asistente de spam"), 4, {
            T("spam assist clicks for you at a steady, even rate.", "el asistente de spam clickea por ti a un ritmo constante."),
            T("hold your spam and it takes over. stop and you", "mantén tu spam y toma el control. al parar,"),
            T("get the button back right away.", "recuperas el botón al instante."),
            T("trigger cps is how fast you must spam to start it (3 to 50).", "cps de activación: qué tan rápido debes spamear para iniciarlo (3 a 50)."),
            T("each mode tile turns it on or off and sets its cps.", "cada recuadro de modo lo activa o apaga y fija sus cps."),
        }, TF_NONE, false, TF_TAB4, TF_NONE };
        if (!mobile) {
            spamStep.lines.push_back(T("f7 (default) turns spam assist on or off anywhere.", "f7 (por defecto) activa o apaga el spam assist en cualquier lugar."));
        }
        steps.push_back(spamStep);
        steps.push_back({ T("fps: resolution", "fps: resolución"), -1, {
            T("this section helps the game run smoother on weak devices.", "esta sección ayuda a que el juego corra más fluido en equipos flojos."),
            T("it has two pages. the buttons at the bottom switch them.", "tiene dos páginas. los botones de abajo cambian entre ellas."),
            T("resolution draws the game smaller, from 100% down to 20%.", "resolución dibuja el juego más pequeño, de 100% a 20%."),
            T("use - / + or a preset. fewer pixels means more fps.", "usa - / + o un preset. menos píxeles significa más fps."),
            T("blurry smooths it, pixelated keeps hard pixels, mixed blends.", "borroso suaviza, pixelado deja píxeles duros, mixto combina."),
            T("msaa 4x smooths jagged edges (pc only). 100% changes nothing.", "msaa 4x suaviza bordes dentados (solo pc). 100% no cambia nada."),
        }, TF_TAB5, true, TF_FPSBOX, TF_NONE });
        steps.push_back({ T("fps: simple mode", "fps: modo simple"), 5, {
            T("simple mode removes what you do not need, to gain fps.", "el modo simple quita lo que no necesitas para ganar fps."),
            T("the big button turns it on or off. while it is off nothing changes.", "el botón grande lo activa o apaga. apagado no cambia nada."),
            T("pick what to remove: player, effect or level particles, icon or fade trail, rings, impacts, spawn fx.", "elige qué quitar: partículas de jugador, efectos o nivel, trail de icono o fade, anillos, impactos, spawn fx."),
            T("better culling skips drawing effects that are off screen.", "mejor culling evita dibujar efectos que están fuera de pantalla."),
            T("the wave trail stays visible. hide wave trail removes it if you want.", "el trail del wave se queda visible. ocultar wave lo quita si quieres."),
            T("all but wave picks everything except the wave. none clears all.", "todo menos wave elige todo menos el wave. ninguno limpia todo."),
            T("every option works alone, so you can pick only one.", "cada opción funciona sola, así que puedes elegir solo una."),
        }, TF_NONE, false, TF_SIMPLEBOX, TF_NONE });
        TutorialStep logStep{ T("log", "registro"), -1, {
            T("a live feed of what after dav is doing:", "un registro en vivo de lo que hace after dav:"),
            T("stage changes, predictions and update checks.", "cambios de etapa, predicciones y actualizaciones."),
            T("copy puts the whole log on your clipboard.", "copiar pasa todo el registro al portapapeles."),
            T("the chips at the bottom show which extras are on:", "las etiquetas de abajo muestran qué extras están activos:"),
            T("console, wave and path.", "consola, wave y ruta."),
        }, TF_TAB0, true, TF_LOGPANE, TF_COPY };
        if (!mobile) {
            logStep.lines.push_back(T("terminal opens the log in its own window.", "terminal abre el registro en su propia ventana."));
        }
        steps.push_back(logStep);
        steps.push_back({ T("settings", "ajustes"), -1, {
            T("pick a theme to change the panel colors. red is the default.", "elige un tema para cambiar los colores del panel. el rojo es el de fábrica."),
            T("glow, style, panel size and font size are right below.", "brillo, estilo, tamaño del panel y del texto están justo debajo."),
            T("sounds picks your click sound.", "sonidos elige el sonido de tu clic."),
            T("credits (top right) shows who helped make this.", "créditos (arriba a la derecha) muestra quién ayudó."),
            T("export copies your tuning as json, import loads it back.", "exportar copia tu ajuste como json, importar lo carga."),
        }, TF_TAB2, true, TF_SWATCHES, TF_CONFIG });
        steps.push_back({ T("you're all set", "¡todo listo!"), -1, {
            T("that's everything.", "eso es todo."),
            T("tap ? any time for help on the section you are in.", "toca ? cuando quieras para ver ayuda de la sección actual."),
            T("interface sounds can be turned off in the mod settings.", "los sonidos de interfaz se apagan en los ajustes del mod."),
            T("tap the after dav logo to see this tour again.", "toca el logo de after dav para ver este recorrido otra vez."),
        }, TF_HELP, false, TF_LOGO, TF_FOOTER });
        return steps;
    }

    float tutorialCardHeight(size_t lineCount) {
        return 142.f + 22.f * static_cast<float>(lineCount);
    }

    CCRect tutorialSkipRect(CCPoint const& origin) {
        return CCRect(origin.x + 22.f, origin.y + 16.f, 100.f, 32.f);
    }

    CCRect tutorialNextRect(CCPoint const& origin) {
        return CCRect(origin.x + TUTORIAL_CARD_W - 22.f - 120.f, origin.y + 16.f, 120.f, 32.f);
    }

    CCRect logoRect() {
        return CCRect(MARGIN, HEADER_Y - 20.f, 150.f, 40.f);
    }

    CCRect tutorialRectFor(int kind, int const* tabOrder) {
        switch (kind) {
            case TF_LOGO: return logoRect();
            case TF_HEADER: return CCRect(CONTENT_RIGHT - 250.f, HEADER_Y - 18.f, 250.f, 36.f);
            case TF_FOOTER: return CCRect(TAB_ITEM_X - 3.f, FOOT_Y - 4.f, TAB_ITEM_W + 6.f, FOOT_H + 8.f);
            case TF_FPSBOX: return CCRect(SPAM_INNER_X - 4.f, FPS_SWITCH_Y - 4.f, SPAM_INNER_W + 8.f, SPAM_CHIP_Y + SPAM_CHIP_H - FPS_SWITCH_Y + 10.f);
            case TF_SIMPLEBOX: return CCRect(SPAM_INNER_X - 4.f, SIMPLE_ROW_Y[2] - 6.f, SPAM_INNER_W + 8.f, SIMPLE_TOP_Y + SIMPLE_TOP_H - SIMPLE_ROW_Y[2] + 12.f);
            case TF_HELP: return CCRect(HELP_X, HELP_Y, HELP_W, DISMISS_HEIGHT);
            case TF_LANG: return CCRect(LANG_X, FOOT_Y, LANG_W, FOOT_H);
            case TF_DISMISS: return CCRect(DISMISS_X, DISMISS_Y, DISMISS_WIDTH, DISMISS_HEIGHT);
            case TF_TAB0:
            case TF_TAB1:
            case TF_TAB2:
            case TF_TAB3:
            case TF_TAB4:
            case TF_TAB5: {
                int const id = tutorialTabFor(kind);
                int slot = id;
                if (tabOrder) {
                    for (int index = 0; index < TAB_COUNT; ++index) {
                        if (tabOrder[index] == id) {
                            slot = index;
                            break;
                        }
                    }
                }
                return tabSlotRect(slot);
            }
            case TF_SIDEBAR: return CCRect(MARGIN, CARD_BOTTOM, SIDEBAR_CARD_W, SIDEBAR_CARD_TOP - CARD_BOTTOM);
            case TF_LOGPANE: return CCRect(LOG_X, 250.f, LOG_WIDTH, CARD_TOP - 250.f);
            case TF_COPY: return CCRect(COPY_X, COPY_Y, COPY_WIDTH, COPY_HEIGHT);
            case TF_STAGETRACK: return CCRect(STAGE_TRACK_X, STAGE_TRACK_Y, STAGE_TRACK_WIDTH, STAGE_TRACK_HEIGHT);
            case TF_CUSTOM: return customAddRect();
            case TF_SLIDER: return CCRect(
                STAGE_BAR_X - 2.f, STAGE_TIMING_WAVE_Y - 20.f,
                STAGE_BAR_WIDTH + 14.f, STAGE_TIMING_ALL_Y - STAGE_TIMING_WAVE_Y + 40.f
            );
            case TF_SWATCHES: return CCRect(
                SWATCH_X - SWATCH_HIT * 0.5f,
                SWATCH_Y - static_cast<float>(THEME_ROW_COUNT - 1) * SWATCH_ROW_PITCH - SWATCH_HIT * 0.5f,
                static_cast<float>(THEMES_PER_ROW - 1) * SWATCH_PITCH + SWATCH_HIT,
                static_cast<float>(THEME_ROW_COUNT - 1) * SWATCH_ROW_PITCH + SWATCH_HIT
            );
            case TF_CONFIG: {
                auto first = configButtonRect(0);
                auto second = configButtonRect(1);
                float left = std::min(first.getMinX(), second.getMinX());
                float right = std::max(first.getMaxX(), second.getMaxX());
                return CCRect(left, first.getMinY(), right - left, first.size.height);
            }
            default: return CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT);
        }
    }

    CCRect padRect(CCRect const& rect, float pad) {
        return CCRect(rect.origin.x - pad, rect.origin.y - pad, rect.size.width + pad * 2.f, rect.size.height + pad * 2.f);
    }

    float rectOverlapArea(CCRect const& first, CCRect const& second) {
        float width = std::min(first.getMaxX(), second.getMaxX()) - std::max(first.getMinX(), second.getMinX());
        float height = std::min(first.getMaxY(), second.getMaxY()) - std::max(first.getMinY(), second.getMinY());
        return (width > 0.f && height > 0.f) ? width * height : 0.f;
    }

    CCPoint tutorialPickCardOrigin(float height, std::vector<CCRect> const& avoid, bool centered) {
        float const xs[3] = { (DECK_WIDTH - TUTORIAL_CARD_W) * 0.5f, 12.f, DECK_WIDTH - 12.f - TUTORIAL_CARD_W };
        if (centered) {
            return CCPoint(xs[0], (DECK_HEIGHT - height) * 0.5f);
        }
        float const ys[2] = { 10.f, DECK_HEIGHT - 10.f - height };
        CCPoint best(xs[0], ys[0]);
        float bestScore = 1e9f;
        for (float y : ys) {
            for (float x : xs) {
                CCRect card(x, y, TUTORIAL_CARD_W, height);
                float score = 0.f;
                for (auto const& rect : avoid) {
                    score += rectOverlapArea(card, padRect(rect, 4.f));
                }
                if (score < bestScore - 0.5f) {
                    bestScore = score;
                    best = CCPoint(x, y);
                }
            }
        }
        return best;
    }

    enum class PrefAction { Page, Style, Toggle, Step, Theme, Key, Close };

    struct PrefHit {
        CCRect rect;
        PrefAction action;
        std::string key;
        int arg;
    };

    constexpr float PREFS_W = 720.f;
    constexpr float PREFS_H = 380.f;
    constexpr int PREFS_PAGE_COUNT = 5;
    constexpr float MINI_BUTTON_W = FOOT_MINI_W;
    constexpr float MINI_BUTTON_X = TAB_ITEM_X;
    constexpr float PREFS_BUTTON_W = FOOT_CONF_W;
    constexpr float PREFS_BUTTON_X = MINI_BUTTON_X + MINI_BUTTON_W + FOOT_GAP;

    CCRect prefsCardRect() {
        return CCRect((DECK_WIDTH - PREFS_W) * 0.5f, (DECK_HEIGHT - PREFS_H) * 0.5f, PREFS_W, PREFS_H);
    }

    CCRect prefsButtonRect() {
        return CCRect(PREFS_BUTTON_X, FOOT_Y, PREFS_BUTTON_W, FOOT_H);
    }

    CCRect miniButtonRect() {
        return CCRect(MINI_BUTTON_X, FOOT_Y, MINI_BUTTON_W, FOOT_H);
    }

    CCRect langButtonRect() {
        return CCRect(LANG_X, FOOT_Y, LANG_W, FOOT_H);
    }

    constexpr int SHEET_TAG = 9173;

    void placeSheet(CCNode* sheet, CCRect const& card) {
        sheet->setContentSize(card.size);
        sheet->ignoreAnchorPointForPosition(false);
        sheet->setAnchorPoint(CCPoint(0.5f, 0.5f));
        sheet->setPosition(CCPoint(card.getMidX(), card.getMidY()));
        sheet->setTag(SHEET_TAG);
    }

    void sheetOpenAnimation(CCNode* sheet, CCRect const& card) {
        sheet->stopAllActions();
        sheet->setScale(0.8f);
        sheet->setPosition(CCPoint(card.getMidX(), card.getMidY() - 26.f));
        sheet->runAction(CCSpawn::create(
            CCEaseBackOut::create(CCScaleTo::create(0.36f, 1.f)),
            CCEaseExponentialOut::create(CCMoveTo::create(0.32f, CCPoint(card.getMidX(), card.getMidY()))),
            nullptr
        ));
    }

    void sheetPopAnimation(CCNode* sheet, CCRect const& card, float from) {
        if (!sheet) {
            return;
        }
        sheet->stopAllActions();
        sheet->setPosition(CCPoint(card.getMidX(), card.getMidY()));
        sheet->setScale(from);
        sheet->runAction(CCEaseBackOut::create(CCScaleTo::create(0.24f, 1.f)));
    }

    void dismissSheetLayer(CCNode* layer) {
        if (!layer) {
            return;
        }
        if (auto* sheet = layer->getChildByTag(SHEET_TAG)) {
            sheet->stopAllActions();
            sheet->runAction(CCSpawn::create(
                CCEaseIn::create(CCScaleTo::create(0.15f, 0.88f), 1.6f),
                CCEaseIn::create(CCMoveBy::create(0.15f, CCPoint(0.f, -18.f)), 1.6f),
                nullptr
            ));
        }
        layer->runAction(CCSequence::create(
            CCDelayTime::create(0.15f),
            CallFuncExt::create([layer] {
                layer->removeFromParentAndCleanup(true);
            }),
            nullptr
        ));
    }

    class AfterflowMini;

    class AfterflowOverlay : public CCLayer {
    public:
        static AfterflowOverlay* create();
        ~AfterflowOverlay() override;
        bool init() override;
        void onEnter() override;
        void onExit() override;
        void refresh();
        void refreshSpam();
        void refreshFps();
        void refreshFpsSwitch();
        void refreshSimple();
        void rebuildDeck();
        void rebuildLauncher();
        void openPanel();
        void closePanel();
        void togglePanel();
        void requestOpenPanel();
        void syncMini();
        void openPrefsFromMini();

    protected:
        bool ccTouchBegan(CCTouch* touch, CCEvent* event) override;
        void ccTouchMoved(CCTouch* touch, CCEvent* event) override;
        void ccTouchEnded(CCTouch* touch, CCEvent* event) override;
        void ccTouchCancelled(CCTouch* touch, CCEvent* event) override;
        void registerWithTouchDispatcher() override;
        bool handleScrollWheel(float y);
#ifdef AFTERFLOW_LEGACY_GEODE
        void scrollWheel(float y, float x) override;
#else
        bool scrollWheel(float y, float x) override;
#endif

    private:
        enum class HitTarget {
            None,
            Outside,
            Dismiss,
            StageBack,
            StageForward,
            CopyLog,
            LogExpand,
            SafeMode,
            Prefs,
            LogPane,
            Terminal,
            StageSlot,
            Tab,
            Chip,
            Theme,
            SettingsRow,
            SettingsStep,
            ImportConfig,
            ExportConfig,
            CopyDiagnostics,
            ModeTick,
            ModeTickReset,
            ModeTicksAuto,
            SpamChip,
            SpamStep,
            SpamTile,
            SpamTileStep,
            FpsChip,
            FpsRes,
            FpsPreset,
            FpsPage,
            SimpleMaster,
            SimpleBulk,
            SimpleOpt,
            ReplayTutorial,
            Credits,
            FloatToggle,
            FloatLook,
            ClickSoundToggle,
            SoundLibrary,
            ModeIcon,
            ModeIconAdd,
            StageAdd,
            CustomRemove,
            StageKey,
            TickAdjust,
            TickField,
            TickSlider,
            OrbToggle,
            TutorialSkip,
            TutorialNext,
            Lang,
            Help,
            Mini,
            Logo,
        };

        void buildDeck();
        void applyTab();
        void applyChip();
        void applyTheme(int index);
        void buildCreditsLayer();
        void closeCreditsLayer();
        void buildPrefsLayer(int animation = 0);
        void closePrefsLayer();
        void dismissPrefsLayer();
        void reopenPrefs(int animation = 0);
        void handlePrefsTap(CCPoint const& point);
        void beginPrefCapture(std::string const& setting);
        void cancelPrefCapture();
        void applyPrefKey(Keybind const& keybind, bool clear);
        void buildSoundLayer(bool animate = false);
        void closeSoundLayer();
        void dismissSoundLayer();
        void drawSoundVolume();
        void drawSoundCells();
        void setSoundVolume(float volume);
        void setSoundVolumeFromX(float x);
        void pickSound(bool touchSet, int variant);
        void handleSoundTap(CCPoint const& point);
        void buildLogLayer();
        void closeLogLayer();
        void exportConfig();
        void importConfig();
        void updateModeIcons();
        void setConfigStatus(std::string const& text, bool ok);
        void layout();
        CCPoint defaultLauncherPosition() const;
        CCPoint clampLauncherPosition(CCPoint const& position) const;
        void saveLauncherPosition();
        void redrawLauncherGlass();
        void launcherGlassTick(float dt);
        void launcherHoldTick(float dt);
        HitTarget hitTest(CCPoint const& point, int* stageSlot = nullptr) const;
        CCNode* nodeForTarget(HitTarget target) const;
        void pressTarget(HitTarget target);
        void restorePressed();
        void performTarget(HitTarget target);
        void startTutorial();
        void showTutorialStep();
        void advanceTutorial();
        void finishTutorial();
        void buildTutorialLayer();
        void beginTutorialMotion(TutorialStep const& step);
        void tutorialFrame(float dt);
        void clearTutorialLayer();
        void drawTabIndicator();
        int tabSlotOfId(int id) const;
        int tabSlotAtY(float y) const;
        void layoutTabLabels();
        void animTick(float dt);
        HitTarget tutorialHit(CCPoint const& point) const;
        void beginTickEdit(int row);
        void endTickEdit();
        void onTickInput(int row, std::string const& text);
        void setSliderFromX(float x);
        void copyLog();
        void pauseForPanel();
        void resumeFromPanel();
        void removePauseLayers();
        void updateHints();
        void beginStageKeyCapture();
        void cancelStageKeyCapture();
        void applyStageKey(Keybind const& keybind, bool clear);
        void tickRefresh(float dt);
        void popupTick(float dt);

        CCLayerColor* m_scrim = nullptr;
        CCNodeRGBA* m_deck = nullptr;
        CCNode* m_launcher = nullptr;
        CCDrawNode* m_launcherGlass = nullptr;
        CCDrawNode* m_shell = nullptr;
        CCDrawNode* m_stageTrack = nullptr;
        CCDrawNode* m_logHighlight = nullptr;
        CCDrawNode* m_statusBeacon = nullptr;
        CCLabelBMFont* m_statusLabel = nullptr;
        CCLabelBMFont* m_statusDetailLabel = nullptr;
        CCLabelBMFont* m_stageIndexLabel = nullptr;
        CCLabelBMFont* m_stageNameLabel = nullptr;
        CCLabelBMFont* m_stageDescriptionLabel = nullptr;
        CCLabelBMFont* m_stagePlaceholderLabel = nullptr;
        CCLabelBMFont* m_activityLabel = nullptr;
        CCLabelBMFont* m_activityCountLabel = nullptr;
        CCLabelBMFont* m_activityLines[LOG_LINE_COUNT] = {};
        CCLabelBMFont* m_stageNameLabels[STAGE_MAX_STAGES] = {};
        CCLabelBMFont* m_stageHintKeyLabel = nullptr;
        CCLabelBMFont* m_stageHintLabel = nullptr;
        CCLabelBMFont* m_panelHintKeyLabel = nullptr;
        CCLabelBMFont* m_panelHintLabel = nullptr;
        CCLabelBMFont* m_copyLabel = nullptr;
        CCDrawNode* m_tabBar = nullptr;
        CCLabelBMFont* m_tabLabels[TAB_COUNT] = {};
        CCNode* m_logPane = nullptr;
        CCNode* m_stagePane = nullptr;
        CCNode* m_modeTicksPane = nullptr;
        CCNode* m_fpsPane = nullptr;
        std::string m_fpsSignature;
        CCDrawNode* m_fpsBar = nullptr;
        CCLabelBMFont* m_fpsStatusLabel = nullptr;
        CCLabelBMFont* m_fpsHintLabel = nullptr;
        CCLabelBMFont* m_fpsDescLabel = nullptr;
        CCLabelBMFont* m_fpsTipLabel = nullptr;
        CCLabelBMFont* m_fpsChipLabels[FPS_CHIP_COUNT] = {};
        CCLabelBMFont* m_fpsResName = nullptr;
        CCLabelBMFont* m_fpsResValue = nullptr;
        CCLabelBMFont* m_fpsResGlyphs[2] = {};
        CCLabelBMFont* m_fpsPresetLabels[FPS_PRESET_COUNT] = {};
        int m_fpsPage = 0;
        std::string m_fpsSwitchSignature;
        CCDrawNode* m_fpsSwitchBar = nullptr;
        CCLabelBMFont* m_fpsSwitchLabels[2] = {};
        CCNode* m_simplePane = nullptr;
        std::string m_simpleSignature;
        CCDrawNode* m_simpleBar = nullptr;
        CCLabelBMFont* m_simpleMasterLabel = nullptr;
        CCLabelBMFont* m_simpleBulkLabels[2] = {};
        CCLabelBMFont* m_simpleOptLabels[SIMPLE_OPT_COUNT] = {};
        CCLabelBMFont* m_simpleInfoLabels[3] = {};
        CCNode* m_spamPane = nullptr;
        std::string m_spamSignature;
        CCDrawNode* m_spamBar = nullptr;
        CCLabelBMFont* m_spamStatusLabel = nullptr;
        CCLabelBMFont* m_spamHintLabel = nullptr;
        CCLabelBMFont* m_spamChipLabels[SPAM_CHIP_COUNT] = {};
        CCLabelBMFont* m_spamStepNames[SPAM_STEP_COUNT] = {};
        CCLabelBMFont* m_spamStepValues[SPAM_STEP_COUNT] = {};
        CCLabelBMFont* m_spamStepGlyphs[SPAM_STEP_COUNT * 2] = {};
        CCLabelBMFont* m_spamTileNames[SM_COUNT] = {};
        CCLabelBMFont* m_spamTileStates[SM_COUNT] = {};
        CCLabelBMFont* m_spamTileValues[SM_COUNT] = {};
        CCLabelBMFont* m_spamTileGlyphs[SM_COUNT * 2] = {};
        CCDrawNode* m_modeTicksBar = nullptr;
        CCLabelBMFont* m_modeTicksHeaderLabel = nullptr;
        CCLabelBMFont* m_modeTicksHintLabel = nullptr;
        CCLabelBMFont* m_modeTickNameLabels[MODE_TICK_COUNT] = {};
        CCLabelBMFont* m_modeTickValueLabels[MODE_TICK_COUNT] = {};
        CCLabelBMFont* m_modeTickBtnLabels[MODE_TICK_COUNT * 4] = {};
        CCLabelBMFont* m_modeTicksAutoLabel = nullptr;
        SimplePlayer* m_modeTickIcons[MODE_TICK_COUNT] = {};
        CCNode* m_modesPane = nullptr;
        CCNode* m_toolsPane = nullptr;
        CCLabelBMFont* m_modesWaveLabel = nullptr;
        CCLabelBMFont* m_modesStageLabel = nullptr;
        CCLabelBMFont* m_modesNameLabels[4] = {};
        CCLabelBMFont* m_modesValueLabels[4] = {};
        CCLabelBMFont* m_toolsTitleLabels[3] = {};
        CCLabelBMFont* m_toolsDescLabels[3] = {};
        CCLabelBMFont* m_stageTimingLabels[4] = {};
        CCLabelBMFont* m_stageKeyLabel = nullptr;
        CCLabelBMFont* m_tickBtnLabels[12] = {};
        CCLabelBMFont* m_tickValueLabels[3] = {};
        CCLabelBMFont* m_orbNameLabel = nullptr;
        CCLabelBMFont* m_orbSwitchLabel = nullptr;
        CCNode* m_tutorialLayer = nullptr;
        int m_tutorialStep = -1;
        CCDrawNode* m_tutShade = nullptr;
        CCDrawNode* m_tutFx = nullptr;
        CCDrawNode* m_tutCursor = nullptr;
        CCDrawNode* m_tutProgress = nullptr;
        CCNode* m_tutCard = nullptr;
        CCRect m_tutSpot = CCRect(0.f, 0.f, 0.f, 0.f);
        CCRect m_tutSpotTarget = CCRect(0.f, 0.f, 0.f, 0.f);
        CCPoint m_tutCardTarget = CCPoint(0.f, 0.f);
        CCPoint m_tutCursorPos = CCPoint(0.f, 0.f);
        float m_tutCardH = 200.f;
        float m_tutTime = 0.f;
        float m_tutAlpha = 0.f;
        float m_tutCursorVis = 0.f;
        float m_tutProgShown = 0.f;
        float m_tutRippleT = -1.f;
        float m_tutPhaseTime = 0.f;
        int m_tutPhase = 2;
        int m_tutKindNow = -1;
        int m_tutFocusNow = -1;
        int m_tutKind2 = -1;
        int m_tutTotal = 1;
        bool m_tutTapNow = false;
        bool m_tutActionDone = false;
        bool m_tutClosing = false;
        float m_tabIndY = -1.f;
        float m_tabIndTarget = 0.f;
        int m_lastAppliedTab = -1;
        float m_barShown[3] = { -1.f, -1.f, -1.f };
        float m_barTarget[3] = { 0.f, 0.f, 0.f };
        TextInput* m_tickInputs[3] = {};
        int m_editingRow = -1;
        bool m_suppressTickInput = false;
        bool m_draggingSlider = false;
        bool m_sliderStartedOver = false;
        int m_sliderRow = -1;
        CCLabelBMFont* m_customAddLabel = nullptr;
        CCLabelBMFont* m_customRemoveLabel = nullptr;
        CCLabelBMFont* m_settingsHeaderLabel = nullptr;
        CCLabelBMFont* m_pageTitleLabel = nullptr;
        CCLabelBMFont* m_themeCaptionLabel = nullptr;
        CCLabelBMFont* m_themeValueLabel = nullptr;
        CCLabelBMFont* m_settingsNameLabels[SETTINGS_CELL_COUNT] = {};
        CCLabelBMFont* m_settingsValueLabels[SETTINGS_CELL_COUNT] = {};
        CCLabelBMFont* m_settingsStepLabels[4] = {};
        CCLabelBMFont* m_settingsHintLabel = nullptr;
        CCLabelBMFont* m_settingsThemeLabels[THEME_COUNT] = {};
        CCDrawNode* m_settingsBar = nullptr;
        CCDrawNode* m_themeSwatches = nullptr;
        CCDrawNode* m_glow = nullptr;
        CCNode* m_modeIconContainer = nullptr;
        std::vector<SimplePlayer*> m_modeIcons;
        std::vector<int>& modeSlots();
        void saveModeSlots();
        std::vector<int> m_modeSlots;
        bool m_modeSlotsLoaded = false;
        CCLabelBMFont* m_configStatusLabel = nullptr;
        CCNode* m_importButton = nullptr;
        CCNode* m_exportButton = nullptr;
        CCNode* m_tutorialButton = nullptr;
        CCNode* m_diagnosticsButton = nullptr;
        CCNode* m_creditsButton = nullptr;
        CCNode* m_floatToggleButton = nullptr;
        CCNode* m_floatLookButton = nullptr;
        CCLabelBMFont* m_floatToggleLabel = nullptr;
        CCNode* m_clickSoundButton = nullptr;
        CCNode* m_soundLibraryButton = nullptr;
        CCLabelBMFont* m_clickSoundLabel = nullptr;
        CCNode* m_creditsLayer = nullptr;
        CCNode* m_prefsLayer = nullptr;
        CCNode* m_prefsButton = nullptr;
        int m_prefsPage = 0;
        std::vector<PrefHit> m_prefHits;
        std::string m_prefCapture;
        CCNode* m_soundLayer = nullptr;
        CCNode* m_soundBarNode = nullptr;
        CCNode* m_soundCellsNode = nullptr;
        bool m_soundDragging = false;
        int m_soundSet = 0;
        CCNode* m_logLayer = nullptr;
        CCNode* m_logExpandButton = nullptr;
        CCNode* m_safeModeButton = nullptr;
        CCLabelBMFont* m_safeModeLabel = nullptr;
        CCLabelBMFont* m_logViewLines[LOG_VIEW_LINE_COUNT] = {};
        CCLabelBMFont* m_logViewTitleLabel = nullptr;
        CCLabelBMFont* m_logViewCountLabel = nullptr;
        CCDrawNode* m_logViewBar = nullptr;
        float m_logScroll = 0.f;
        float m_logViewScroll = 0.f;
        size_t m_logLastCount = 0;
        bool m_logDragging = false;
        bool m_logDragMoved = false;
        float m_logDragStartY = 0.f;
        float m_logDragBase = 0.f;
        bool m_logViewDragging = false;
        bool m_logViewDragMoved = false;
        float m_logViewDragStartY = 0.f;
        float m_logViewDragBase = 0.f;
        int m_activeTab = 0;
        int const m_tabOrder[TAB_COUNT] = { 1, 3, 4, 5, 0, 2 };
        int m_tabDragSlot = -1;
        bool m_tabDragActive = false;
        float m_tabDragStartY = 0.f;
        float m_tabDragY = 0.f;
        CCDrawNode* m_chipBar = nullptr;
        CCLabelBMFont* m_chipLabels[CHIP_COUNT] = {};
        CCNode* m_stageBackButton = nullptr;
        CCNode* m_stageForwardButton = nullptr;
        CCNode* m_copyButton = nullptr;
        CCNode* m_dismissButton = nullptr;
        CCNode* m_langButton = nullptr;
        CCNode* m_miniButton = nullptr;
        AfterflowMini* m_mini = nullptr;
        CCNode* m_helpButton = nullptr;
        CCNode* m_terminalButton = nullptr;
        CCRect m_safeArea;
        CCPoint m_launcherPosition;
        CCPoint m_launcherDragStart;
        CCPoint m_launcherDragOffset;
        float m_deckScale = 1.f;
        float m_launcherScale = 1.f;
        bool m_isOpen = false;
        bool m_popupHidden = false;
        bool m_didPauseForPanel = false;
        bool m_openQueued = false;
        bool m_isDraggingLauncher = false;
        bool m_launcherMoved = false;
        bool m_launcherLongPressed = false;
        bool m_launcherGlassLive = false;
        HitTarget m_pressedTarget = HitTarget::None;
        int m_pressedStageSlot = -1;
        CCNode* m_pressedNode = nullptr;
    };

    constexpr float MINI_WIDTH = 216.f;
    constexpr float MINI_HEADER = 32.f;
    constexpr float MINI_PAD = 9.f;
    constexpr float MINI_CELL_H = 26.f;
    constexpr float MINI_GAP = 5.f;
    constexpr float MINI_ICON = 24.f;
    constexpr float MINI_BOTTOM = 18.f;
    constexpr float MINI_HANDLE = 26.f;
    constexpr float MINI_DRAG_SLOP = 8.f;
    constexpr float MINI_SCALE_MIN = 0.5f;
    constexpr float MINI_SCALE_MAX = 2.4f;
    constexpr float MINI_OPACITY_MIN = 0.3f;
    constexpr int MINI_COLUMNS = 4;
    constexpr int MINI_SWATCH_COLUMNS = 8;
    constexpr float MINI_PI = 3.14159265f;
    constexpr char const* MINI_MODE_KEY = "mini-mode";
    constexpr char const* MINI_OPACITY_KEY = "mini-opacity";
    constexpr char const* MINI_X_KEY = "mini-x";
    constexpr char const* MINI_Y_KEY = "mini-y";
    constexpr char const* MINI_SCALE_KEY = "mini-scale";

    bool miniRequested() {
        return Mod::get()->getSettingValue<bool>(MINI_MODE_KEY);
    }

    float miniOpacity() {
        float const value = static_cast<float>(Mod::get()->getSettingValue<double>(MINI_OPACITY_KEY));
        return std::clamp(value, MINI_OPACITY_MIN, 1.f);
    }

    ccColor3B miniInkOn(ccColor3B color) {
        float const luminance = 0.299f * color.r + 0.587f * color.g + 0.114f * color.b;
        return luminance > 150.f ? color3(18, 19, 24) : color3(250, 250, 252);
    }

    bool miniLite() {
        if (potatoMode()) {
            return true;
        }
        auto* manager = GameManager::get();
        return manager && manager->m_playLayer;
    }

    std::string miniUpper(std::string text) {
        for (auto& character : text) {
            character = static_cast<char>(std::toupper(static_cast<unsigned char>(character)));
        }
        return text;
    }

    int miniStyleIndex() {
        return potatoMode() ? 2 : (getUIGlass() ? 1 : 0);
    }

    CCRect miniPlayArea() {
        auto winSize = CCDirector::get()->getWinSize();
        auto area = geode::utils::getSafeAreaRect();
        if (area.size.width <= 1.f || area.size.height <= 1.f) {
            area = CCRect(0.f, 0.f, winSize.width, winSize.height);
        }
        return area;
    }

    class AfterflowMini : public CCLayer {
    public:
        static AfterflowMini* create(AfterflowOverlay* owner) {
            auto* mini = new AfterflowMini();
            if (mini && mini->init(owner)) {
                mini->autorelease();
                return mini;
            }
            delete mini;
            return nullptr;
        }

        bool init(AfterflowOverlay* owner) {
            if (!CCLayer::init()) {
                return false;
            }
            m_owner = owner;
            setAnchorPoint(CCPoint(0.f, 0.f));
            setPosition(CCPoint(0.f, 0.f));
            setTouchMode(kCCTouchesOneByOne);
            setTouchPriority(-1001);
            setTouchEnabled(true);
            setVisible(false);

            m_shadow = makeDrawNode();
            m_bg = makeDrawNode();
            m_content = CCNode::create();
            m_root = CCNode::create();
            if (!m_shadow || !m_bg || !m_content || !m_root) {
                return false;
            }
            m_root->setAnchorPoint(CCPoint(0.f, 0.f));
            m_root->addChild(m_shadow, 0);
            m_root->addChild(m_bg, 1);
            m_root->addChild(m_content, 2);
            addChild(m_root);

            m_scale = defaultScale();
            loadGeometry();
            return true;
        }

        bool shown() const {
            return m_shown;
        }

        void setShown(bool shown) {
            if (shown == m_shown) {
                return;
            }
            m_shown = shown;
            setVisible(shown);
            resetGesture();
            unschedule(schedule_selector(AfterflowMini::glassTick));
            if (!shown) {
                return;
            }
            m_signature.clear();
            loadGeometry();
            rebuild();
            refreshBackdrop();
            schedule(schedule_selector(AfterflowMini::glassTick), 0.4f);
        }

        void refresh() {
            if (!m_shown || !m_root) {
                return;
            }
            if (signature() == m_signature) {
                return;
            }
            rebuild();
        }

        void onExit() override {
            resetGesture();
            unschedule(schedule_selector(AfterflowMini::glassTick));
            CCLayer::onExit();
        }

    protected:
        void registerWithTouchDispatcher() override {
            CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -1001, true);
        }

        bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
            if (!touch || !touchable()) {
                return false;
            }
            CCPoint const world = touch->getLocation();
            if (m_touchA >= 0) {
                if (m_touchB >= 0 || !worldPanelRect(40.f).containsPoint(world)) {
                    return false;
                }
                m_touchB = touch->getID();
                m_posB = world;
                beginPinch();
                return true;
            }
            CCPoint const local = m_root->convertToNodeSpace(world);
            bool const onHandle = handleRect().containsPoint(local);
            if (!onHandle && !CCRect(0.f, 0.f, MINI_WIDTH, m_height).containsPoint(local)) {
                return false;
            }
            m_touchA = touch->getID();
            m_posA = world;
            m_startWorld = world;
            m_gestureTopLeft = m_topLeft;
            m_gestureScale = m_scale;
            m_pressedItem = -1;
            if (onHandle) {
                m_gesture = Gesture::Resize;
                return true;
            }
            m_gesture = Gesture::Press;
            m_pressedItem = itemAt(local);
            if (m_pressedItem >= 0) {
                drawBackground();
            }
            return true;
        }

        void ccTouchMoved(CCTouch* touch, CCEvent*) override {
            if (!touch) {
                return;
            }
            int const id = touch->getID();
            CCPoint const world = touch->getLocation();
            if (id == m_touchB) {
                m_posB = world;
                if (m_gesture == Gesture::Pinch) {
                    updatePinch();
                }
                return;
            }
            if (id != m_touchA) {
                return;
            }
            m_posA = world;
            switch (m_gesture) {
                case Gesture::Pinch:
                    updatePinch();
                    break;
                case Gesture::Press: {
                    float const dx = world.x - m_startWorld.x;
                    float const dy = world.y - m_startWorld.y;
                    if (dx * dx + dy * dy < MINI_DRAG_SLOP * MINI_DRAG_SLOP) {
                        break;
                    }
                    m_gesture = Gesture::Drag;
                    if (m_pressedItem >= 0) {
                        m_pressedItem = -1;
                        drawBackground();
                    }
                    dragTo(world);
                    break;
                }
                case Gesture::Drag:
                    dragTo(world);
                    break;
                case Gesture::Resize: {
                    CCPoint const anchor = m_gestureTopLeft;
                    float const startLength = std::max(12.f, distance(m_startWorld, anchor));
                    float const nowLength = distance(world, anchor);
                    m_scale = clampScale(m_gestureScale * nowLength / startLength);
                    m_topLeft = anchor;
                    clampTopLeft();
                    applyTransform();
                    break;
                }
                default:
                    break;
            }
        }

        void ccTouchEnded(CCTouch* touch, CCEvent*) override {
            finishTouch(touch, true);
        }

        void ccTouchCancelled(CCTouch* touch, CCEvent*) override {
            finishTouch(touch, false);
        }

    private:
        enum class Hit {
            None,
            Stage,
            Gear,
            Expand,
            Close,
            Orb,
            Spam,
            Theme,
            Style,
            SizeDown,
            SizeUp,
            OpacityDown,
            OpacityUp,
            Language,
            More,
        };

        enum class Look {
            Chip,
            Toggle,
            Button,
            Swatch,
            Minus,
            Plus,
            Caption,
            Value,
            Icon,
        };

        enum class Gesture {
            None,
            Press,
            Drag,
            Resize,
            Pinch,
            Spent,
        };

        enum class Page {
            Modes,
            Settings,
        };

        struct Item {
            Hit hit = Hit::None;
            Look look = Look::Caption;
            int index = 0;
            float top = 0.f;
            CCRect rect = CCRect(0.f, 0.f, 0.f, 0.f);
            std::string text;
            bool on = false;
            bool warn = false;
            bool left = false;
            ccColor3B tint = { 255, 255, 255 };
        };

        AfterflowOverlay* m_owner = nullptr;
        CCNode* m_root = nullptr;
        CCNode* m_content = nullptr;
        CCDrawNode* m_shadow = nullptr;
        CCDrawNode* m_bg = nullptr;
        std::vector<Item> m_items;
        std::string m_signature;
        Page m_page = Page::Modes;
        Gesture m_gesture = Gesture::None;
        CCPoint m_topLeft = CCPoint(0.f, 0.f);
        CCPoint m_startWorld = CCPoint(0.f, 0.f);
        CCPoint m_gestureTopLeft = CCPoint(0.f, 0.f);
        CCPoint m_posA = CCPoint(0.f, 0.f);
        CCPoint m_posB = CCPoint(0.f, 0.f);
        float m_scale = 1.f;
        float m_gestureScale = 1.f;
        float m_pinchStart = 1.f;
        float m_height = 120.f;
        float m_opacity = 1.f;
        int m_touchA = -1;
        int m_touchB = -1;
        int m_pressedItem = -1;
        bool m_shown = false;

        static float distance(CCPoint const& a, CCPoint const& b) {
            float const dx = a.x - b.x;
            float const dy = a.y - b.y;
            return std::sqrt(dx * dx + dy * dy);
        }

        static float defaultScale() {
            return isMobileHost() ? 0.85f : 1.f;
        }

        void dragTo(CCPoint const& world) {
            m_topLeft = CCPoint(
                m_gestureTopLeft.x + (world.x - m_startWorld.x),
                m_gestureTopLeft.y + (world.y - m_startWorld.y)
            );
            clampTopLeft();
            applyTransform();
        }

        bool touchable() {
            if (!m_shown || !m_root || !isRunning()) {
                return false;
            }
            for (CCNode* node = this; node; node = node->getParent()) {
                if (!node->isVisible()) {
                    return false;
                }
            }
            return true;
        }

        CCRect handleRect() const {
            return CCRect(MINI_WIDTH - MINI_HANDLE, -6.f, MINI_HANDLE + 6.f, MINI_HANDLE + 6.f);
        }

        CCRect worldPanelRect(float margin) const {
            float const width = MINI_WIDTH * m_scale;
            float const height = m_height * m_scale;
            return CCRect(m_topLeft.x - margin, m_topLeft.y - height - margin, width + margin * 2.f, height + margin * 2.f);
        }

        float maxScale() const {
            auto const area = miniPlayArea();
            float const fitWidth = (area.size.width - 4.f) / MINI_WIDTH;
            float const fitHeight = (area.size.height - 4.f) / std::max(m_height, 1.f);
            return std::max(MINI_SCALE_MIN, std::min({ MINI_SCALE_MAX, fitWidth, fitHeight }));
        }

        float clampScale(float value) const {
            return std::clamp(value, MINI_SCALE_MIN, maxScale());
        }

        void clampTopLeft() {
            auto const area = miniPlayArea();
            float const width = MINI_WIDTH * m_scale;
            float const height = m_height * m_scale;
            float const minX = area.getMinX() + 2.f;
            float const maxX = std::max(minX, area.getMaxX() - width - 2.f);
            float const minY = area.getMinY() + height + 2.f;
            float const maxY = std::max(minY, area.getMaxY() - 2.f);
            m_topLeft.x = std::clamp(m_topLeft.x, minX, maxX);
            m_topLeft.y = std::clamp(m_topLeft.y, minY, maxY);
        }

        void applyTransform() {
            if (!m_root) {
                return;
            }
            m_root->setScale(m_scale);
            m_root->setPosition(CCPoint(m_topLeft.x, m_topLeft.y - m_height * m_scale));
        }

        void loadGeometry() {
            auto const area = miniPlayArea();
            auto* mod = Mod::get();
            double const savedX = mod->getSavedValue<double>(MINI_X_KEY, -1.0);
            double const savedY = mod->getSavedValue<double>(MINI_Y_KEY, -1.0);
            double const savedScale = mod->getSavedValue<double>(MINI_SCALE_KEY, -1.0);
            m_scale = savedScale > 0.0 ? static_cast<float>(savedScale) : defaultScale();
            m_scale = clampScale(m_scale);
            if (savedX >= 0.0 && savedX <= 1.0 && savedY >= 0.0 && savedY <= 1.5) {
                m_topLeft = CCPoint(
                    area.getMinX() + static_cast<float>(savedX) * area.size.width,
                    area.getMinY() + static_cast<float>(savedY) * area.size.height
                );
            }
            else {
                m_topLeft = CCPoint(area.getMaxX() - MINI_WIDTH * m_scale - 14.f, area.getMaxY() - 64.f);
            }
            clampTopLeft();
        }

        void saveGeometry() {
            auto const area = miniPlayArea();
            auto* mod = Mod::get();
            mod->setSavedValue<double>(MINI_X_KEY, (m_topLeft.x - area.getMinX()) / std::max(1.f, area.size.width));
            mod->setSavedValue<double>(MINI_Y_KEY, (m_topLeft.y - area.getMinY()) / std::max(1.f, area.size.height));
            mod->setSavedValue<double>(MINI_SCALE_KEY, m_scale);
        }

        void resetGesture() {
            m_gesture = Gesture::None;
            m_touchA = -1;
            m_touchB = -1;
            if (m_pressedItem >= 0) {
                m_pressedItem = -1;
                if (m_bg && m_shown) {
                    drawBackground();
                }
            }
        }

        void beginPinch() {
            m_gesture = Gesture::Pinch;
            if (m_pressedItem >= 0) {
                m_pressedItem = -1;
                drawBackground();
            }
            m_pinchStart = std::max(12.f, distance(m_posA, m_posB));
            m_gestureScale = m_scale;
            m_gestureTopLeft = m_topLeft;
            m_startWorld = CCPoint((m_posA.x + m_posB.x) * 0.5f, (m_posA.y + m_posB.y) * 0.5f);
        }

        void updatePinch() {
            CCPoint const center((m_posA.x + m_posB.x) * 0.5f, (m_posA.y + m_posB.y) * 0.5f);
            float const ratio = distance(m_posA, m_posB) / m_pinchStart;
            CCPoint const origin(m_gestureTopLeft.x, m_gestureTopLeft.y - m_height * m_gestureScale);
            CCPoint const pivot(
                (m_startWorld.x - origin.x) / m_gestureScale,
                (m_startWorld.y - origin.y) / m_gestureScale
            );
            float const nextScale = clampScale(m_gestureScale * ratio);
            CCPoint const nextOrigin(center.x - pivot.x * nextScale, center.y - pivot.y * nextScale);
            m_scale = nextScale;
            m_topLeft = CCPoint(nextOrigin.x, nextOrigin.y + m_height * nextScale);
            clampTopLeft();
            applyTransform();
        }

        void finishTouch(CCTouch* touch, bool allowAction) {
            if (!touch) {
                return;
            }
            int const id = touch->getID();
            if (id == m_touchB) {
                m_touchB = -1;
                if (m_gesture == Gesture::Pinch) {
                    m_gesture = Gesture::Spent;
                    saveGeometry();
                    rebuild();
                    refreshBackdrop();
                }
                return;
            }
            if (id != m_touchA) {
                return;
            }
            Gesture const gesture = m_gesture;
            int const pressed = m_pressedItem;
            m_touchA = -1;
            m_touchB = -1;
            m_gesture = Gesture::None;
            m_pressedItem = -1;
            switch (gesture) {
                case Gesture::Press: {
                    drawBackground();
                    if (!allowAction || pressed < 0 || pressed >= static_cast<int>(m_items.size())) {
                        break;
                    }
                    CCPoint const local = m_root->convertToNodeSpace(touch->getLocation());
                    if (itemAt(local) != pressed) {
                        break;
                    }
                    Item const item = m_items[pressed];
                    act(item.hit, item.index);
                    break;
                }
                case Gesture::Drag:
                    saveGeometry();
                    refreshBackdrop();
                    break;
                case Gesture::Resize:
                case Gesture::Pinch:
                    saveGeometry();
                    rebuild();
                    refreshBackdrop();
                    break;
                default:
                    break;
            }
        }

        int itemAt(CCPoint const& local) const {
            for (int index = static_cast<int>(m_items.size()) - 1; index >= 0; --index) {
                auto const& item = m_items[index];
                if (item.hit == Hit::None) {
                    continue;
                }
                if (item.rect.containsPoint(local)) {
                    return index;
                }
            }
            return -1;
        }

        void refreshBackdrop() {
            if (m_shown && getUIGlass()) {
                glass::captureBackdrop(this);
            }
        }

        void glassTick(float) {
            refresh();
            if (!m_shown || !getUIGlass() || m_gesture != Gesture::None) {
                return;
            }
            auto* manager = GameManager::get();
            if (manager && manager->m_playLayer) {
                return;
            }
            glass::captureBackdrop(this);
        }

        std::string signature() const {
            ccColor3B const primary = getUIPrimaryColor();
            ccColor3B const surface = getUISurfaceColor();
            ccColor3B const text = getUITextColor();
            return fmt::format(
                "{}|{}|{}|{}|{}|{}|{}|{}|{:.2f}|{}|{:.2f}|{}|{:02x}{:02x}{:02x}|{:02x}{:02x}{:02x}|{:02x}{:02x}{:02x}",
                state.stageIndex, stageTotalCount(), state.isEnabled, state.orbBufferEnabled,
                Mod::get()->getSettingValue<bool>("spam-enabled"), static_cast<int>(m_page), miniStyleIndex(),
                uiSpanish(), miniOpacity(), getUIGlow(), getUIFontScale(), miniLite(),
                primary.r, primary.g, primary.b, surface.r, surface.g, surface.b, text.r, text.g, text.b
            );
        }

        void buildItems() {
            m_items.clear();
            float const width = MINI_WIDTH;
            float cursor = MINI_HEADER + 2.f;
            float const iconTop = (MINI_HEADER - MINI_ICON) * 0.5f;
            bool const settingsPage = m_page == Page::Settings;

            auto push = [this](Item item) {
                m_items.push_back(std::move(item));
            };

            Item close;
            close.hit = Hit::Close;
            close.look = Look::Icon;
            close.top = iconTop;
            close.rect = CCRect(width - MINI_PAD - MINI_ICON, 0.f, MINI_ICON, MINI_ICON);
            push(close);

            Item expand;
            expand.hit = Hit::Expand;
            expand.look = Look::Icon;
            expand.top = iconTop;
            expand.rect = CCRect(width - MINI_PAD - MINI_ICON * 2.f - 4.f, 0.f, MINI_ICON, MINI_ICON);
            push(expand);

            Item gear;
            gear.hit = Hit::Gear;
            gear.look = Look::Icon;
            gear.top = iconTop;
            gear.on = settingsPage;
            gear.rect = CCRect(width - MINI_PAD - MINI_ICON * 3.f - 8.f, 0.f, MINI_ICON, MINI_ICON);
            push(gear);

            float const innerWidth = width - MINI_PAD * 2.f;

            if (!settingsPage) {
                int const total = stageTotalCount();
                int const rows = (total + MINI_COLUMNS - 1) / MINI_COLUMNS;
                float const cellWidth = (innerWidth - MINI_GAP * static_cast<float>(MINI_COLUMNS - 1)) / static_cast<float>(MINI_COLUMNS);
                for (int index = 0; index < total; ++index) {
                    int const row = index / MINI_COLUMNS;
                    int const column = index % MINI_COLUMNS;
                    Item chip;
                    chip.hit = Hit::Stage;
                    chip.look = Look::Chip;
                    chip.index = index;
                    chip.top = cursor + static_cast<float>(row) * (MINI_CELL_H + MINI_GAP);
                    chip.rect = CCRect(MINI_PAD + static_cast<float>(column) * (cellWidth + MINI_GAP), 0.f, cellWidth, MINI_CELL_H);
                    chip.text = miniUpper(stageLabelAt(index));
                    chip.on = index == state.stageIndex;
                    chip.warn = !stageEnabledAt(index);
                    push(chip);
                }
                cursor += static_cast<float>(rows) * (MINI_CELL_H + MINI_GAP) + 3.f;

                float const half = (innerWidth - MINI_GAP) * 0.5f;
                Item orb;
                orb.hit = Hit::Orb;
                orb.look = Look::Toggle;
                orb.top = cursor;
                orb.rect = CCRect(MINI_PAD, 0.f, half, MINI_CELL_H);
                orb.text = "ORB";
                orb.on = state.orbBufferEnabled;
                push(orb);

                Item spam;
                spam.hit = Hit::Spam;
                spam.look = Look::Toggle;
                spam.top = cursor;
                spam.rect = CCRect(MINI_PAD + half + MINI_GAP, 0.f, half, MINI_CELL_H);
                spam.text = "SPAM";
                spam.on = Mod::get()->getSettingValue<bool>("spam-enabled");
                push(spam);
                cursor += MINI_CELL_H + 8.f;

                Item caption;
                caption.look = Look::Caption;
                caption.top = cursor;
                caption.left = true;
                caption.rect = CCRect(MINI_PAD, 0.f, innerWidth, 12.f);
                caption.text = stageText();
                caption.warn = !state.isEnabled;
                push(caption);
                cursor += 14.f;
            }
            else {
                int const styleNow = miniStyleIndex();
                static char const* const styleEn[3] = { "classic", "glass", "potato" };
                static char const* const styleEs[3] = { "clásico", "cristal", "patata" };

                Item styleCaption;
                styleCaption.look = Look::Caption;
                styleCaption.left = true;
                styleCaption.top = cursor + 7.f;
                styleCaption.rect = CCRect(MINI_PAD, 0.f, 60.f, 12.f);
                styleCaption.text = tr2("style", "estilo");
                push(styleCaption);

                Item styleButton;
                styleButton.hit = Hit::Style;
                styleButton.look = Look::Button;
                styleButton.top = cursor;
                styleButton.rect = CCRect(MINI_PAD + 64.f, 0.f, innerWidth - 64.f, MINI_CELL_H);
                styleButton.text = uiSpanish() ? styleEs[styleNow] : styleEn[styleNow];
                push(styleButton);
                cursor += MINI_CELL_H + 7.f;

                Item colorCaption;
                colorCaption.look = Look::Caption;
                colorCaption.left = true;
                colorCaption.top = cursor;
                colorCaption.rect = CCRect(MINI_PAD, 0.f, innerWidth, 12.f);
                colorCaption.text = tr2("color", "color");
                push(colorCaption);
                cursor += 15.f;

                ccColor3B const currentPrimary = getUIPrimaryColor();
                float const pitch = innerWidth / static_cast<float>(MINI_SWATCH_COLUMNS);
                int const swatchRows = (THEME_COUNT + MINI_SWATCH_COLUMNS - 1) / MINI_SWATCH_COLUMNS;
                for (int index = 0; index < THEME_COUNT; ++index) {
                    int const row = index / MINI_SWATCH_COLUMNS;
                    int const column = index % MINI_SWATCH_COLUMNS;
                    ccColor3B const themePrimary = hexColor(THEMES[index].primary);
                    Item swatch;
                    swatch.hit = Hit::Theme;
                    swatch.look = Look::Swatch;
                    swatch.index = index;
                    swatch.top = cursor + static_cast<float>(row) * 22.f;
                    swatch.rect = CCRect(MINI_PAD + static_cast<float>(column) * pitch, 0.f, pitch, 22.f);
                    swatch.tint = themePrimary;
                    swatch.on = themePrimary.r == currentPrimary.r && themePrimary.g == currentPrimary.g && themePrimary.b == currentPrimary.b;
                    push(swatch);
                }
                cursor += static_cast<float>(swatchRows) * 22.f + 6.f;

                auto stepper = [&](std::string const& caption, std::string const& value, Hit down, Hit up) {
                    Item label;
                    label.look = Look::Caption;
                    label.left = true;
                    label.top = cursor + 7.f;
                    label.rect = CCRect(MINI_PAD, 0.f, 60.f, 12.f);
                    label.text = caption;
                    push(label);

                    float const buttonSize = 26.f;
                    Item minus;
                    minus.hit = down;
                    minus.look = Look::Minus;
                    minus.top = cursor;
                    minus.rect = CCRect(MINI_PAD + 64.f, 0.f, buttonSize, MINI_CELL_H);
                    push(minus);

                    Item plus;
                    plus.hit = up;
                    plus.look = Look::Plus;
                    plus.top = cursor;
                    plus.rect = CCRect(width - MINI_PAD - buttonSize, 0.f, buttonSize, MINI_CELL_H);
                    push(plus);

                    Item number;
                    number.look = Look::Value;
                    number.top = cursor;
                    number.rect = CCRect(MINI_PAD + 64.f + buttonSize, 0.f, innerWidth - 64.f - buttonSize * 2.f, MINI_CELL_H);
                    number.text = value;
                    push(number);
                    cursor += MINI_CELL_H + 5.f;
                };

                stepper(
                    tr2("size", "tamaño"),
                    fmt::format("{}%", static_cast<int>(std::lround(m_scale * 100.f))),
                    Hit::SizeDown, Hit::SizeUp
                );
                stepper(
                    tr2("opacity", "opacidad"),
                    fmt::format("{}%", static_cast<int>(std::lround(miniOpacity() * 100.f))),
                    Hit::OpacityDown, Hit::OpacityUp
                );

                float const half = (innerWidth - MINI_GAP) * 0.5f;
                Item language;
                language.hit = Hit::Language;
                language.look = Look::Button;
                language.top = cursor + 2.f;
                language.rect = CCRect(MINI_PAD, 0.f, half, MINI_CELL_H);
                language.text = uiSpanish() ? "EN" : "ES";
                push(language);

                Item more;
                more.hit = Hit::More;
                more.look = Look::Button;
                more.top = cursor + 2.f;
                more.rect = CCRect(MINI_PAD + half + MINI_GAP, 0.f, half, MINI_CELL_H);
                more.text = "conf";
                push(more);
                cursor += MINI_CELL_H + 4.f;
            }

            m_height = cursor + MINI_BOTTOM;
            for (auto& item : m_items) {
                item.rect.origin.y = m_height - item.top - item.rect.size.height;
            }
        }

        void drawGear(CCPoint const& center, float radius, ccColor4F color) {
            for (int tooth = 0; tooth < 8; ++tooth) {
                float const angle = static_cast<float>(tooth) * MINI_PI * 0.25f;
                CCPoint const direction(std::cos(angle), std::sin(angle));
                m_bg->drawSegment(
                    ccpAdd(center, ccpMult(direction, radius * 0.66f)),
                    ccpAdd(center, ccpMult(direction, radius)),
                    1.5f,
                    color
                );
            }
            m_bg->drawCircle(center, radius * 0.7f, color4(0, 0, 0, 0), 1.6f, color, 22);
            m_bg->drawCircle(center, radius * 0.24f, color, 0.f, color4(0, 0, 0, 0), 14);
        }

        void drawExpand(CCPoint const& center, float reach, ccColor4F color) {
            CCPoint const a(center.x - reach, center.y - reach);
            CCPoint const b(center.x + reach, center.y + reach);
            m_bg->drawSegment(a, b, 1.3f, color);
            float const head = 4.5f;
            m_bg->drawSegment(b, CCPoint(b.x - head, b.y), 1.3f, color);
            m_bg->drawSegment(b, CCPoint(b.x, b.y - head), 1.3f, color);
            m_bg->drawSegment(a, CCPoint(a.x + head, a.y), 1.3f, color);
            m_bg->drawSegment(a, CCPoint(a.x, a.y + head), 1.3f, color);
        }

        void drawCross(CCPoint const& center, float reach, ccColor4F color) {
            m_bg->drawSegment(CCPoint(center.x - reach, center.y - reach), CCPoint(center.x + reach, center.y + reach), 1.4f, color);
            m_bg->drawSegment(CCPoint(center.x - reach, center.y + reach), CCPoint(center.x + reach, center.y - reach), 1.4f, color);
        }

        void drawBackground() {
            if (!m_bg || !m_shadow) {
                return;
            }
            glass::clear(m_bg);
            m_shadow->clear();
            m_opacity = miniOpacity();
            float const op = m_opacity;
            auto A = [op](int alpha) {
                return std::clamp(static_cast<int>(static_cast<float>(alpha) * op), 0, 255);
            };
            ccColor4F const none = color4(0, 0, 0, 0);
            bool const lite = miniLite();
            int style = miniStyleIndex();
            if (lite && style == 1) {
                style = 0;
            }
            ccColor3B const surface = getUISurfaceColor();
            ccColor3B const shellTint = color3(
                static_cast<int>(surface.r * 0.88f),
                static_cast<int>(surface.g * 0.88f),
                static_cast<int>(surface.b * 0.92f)
            );
            float const width = MINI_WIDTH;
            float const radius = style == 2 ? 8.f : 16.f;
            CCRect const full(0.f, 0.f, width, m_height);

            if (style != 2 && !lite) {
                if (getUIGlow()) {
                    for (int ring = 4; ring >= 1; --ring) {
                        float const spread = 3.f * static_cast<float>(ring);
                        drawCurvedRectFlat(
                            m_shadow,
                            CCRect(-spread, -spread, width + spread * 2.f, m_height + spread * 2.f),
                            radius + spread,
                            color4(accentColor(), A(5)),
                            none,
                            0.f
                        );
                    }
                }
                drawCurvedRectFlat(m_shadow, CCRect(-3.f, -6.f, width + 6.f, m_height + 6.f), radius + 3.f, color4(0, 0, 0, A(78)), none, 0.f);
            }

            if (style == 1) {
                drawCurvedRectFlat(m_shadow, full, radius, color4(shellTint, A(120)), none, 0.f);
                drawCurvedRect(m_bg, full, radius, color4(shellTint, A(205)), color4(255, 255, 255, A(90)), 1.f);
            }
            else if (style == 0) {
                drawCurvedRectFlat(m_bg, full, radius, color4(shellTint, A(252)), color4(accentColor(), A(120)), 1.f);
            }
            else {
                drawCurvedRectFlat(m_bg, full, radius, color4(shellTint, A(255)), panelTint(A(40)), 1.f);
            }

            float const itemRadius = style == 2 ? 4.f : 8.f;
            for (int index = 0; index < static_cast<int>(m_items.size()); ++index) {
                auto const& item = m_items[index];
                bool const pressed = index == m_pressedItem;
                CCRect const rect = item.rect;
                CCPoint const center(rect.getMidX(), rect.getMidY());
                switch (item.look) {
                    case Look::Chip: {
                        if (item.on) {
                            ccColor3B const fill = item.warn ? warningColor() : accentColor();
                            drawCurvedRectFlat(m_bg, rect, itemRadius, color4(fill, A(pressed ? 255 : 238)), panelTint(A(60)), 1.f);
                        }
                        else {
                            drawCurvedRectFlat(m_bg, rect, itemRadius, panelTint(A(pressed ? 40 : 14)), panelTint(A(42)), 1.f);
                        }
                        break;
                    }
                    case Look::Toggle: {
                        float const dotX = rect.getMinX() + 11.f;
                        if (item.on) {
                            drawCurvedRectFlat(m_bg, rect, itemRadius, color4(accentColor(), A(pressed ? 90 : 54)), color4(accentColor(), A(210)), 1.f);
                            m_bg->drawCircle(CCPoint(dotX, center.y), 4.f, color4(accentColor(), A(255)), 0.f, none, 16);
                        }
                        else {
                            drawCurvedRectFlat(m_bg, rect, itemRadius, panelTint(A(pressed ? 30 : 10)), panelTint(A(38)), 1.f);
                            m_bg->drawCircle(CCPoint(dotX, center.y), 3.f, panelTint(A(80)), 0.f, none, 16);
                        }
                        break;
                    }
                    case Look::Button:
                        drawCurvedRectFlat(m_bg, rect, itemRadius, color4(accentColor(), A(pressed ? 70 : 32)), color4(accentColor(), A(130)), 1.f);
                        break;
                    case Look::Minus:
                    case Look::Plus: {
                        drawCurvedRectFlat(m_bg, rect, itemRadius, panelTint(A(pressed ? 34 : 12)), panelTint(A(40)), 1.f);
                        ccColor4F const glyph = color4(softTextColor(), A(255));
                        m_bg->drawSegment(CCPoint(center.x - 5.f, center.y), CCPoint(center.x + 5.f, center.y), 1.3f, glyph);
                        if (item.look == Look::Plus) {
                            m_bg->drawSegment(CCPoint(center.x, center.y - 5.f), CCPoint(center.x, center.y + 5.f), 1.3f, glyph);
                        }
                        break;
                    }
                    case Look::Swatch: {
                        m_bg->drawCircle(center, 7.5f, color4(item.tint, A(255)), 1.f, panelTint(A(60)), 22);
                        if (item.on) {
                            m_bg->drawCircle(center, 10.5f, none, 1.8f, color4(onSurfaceStrong(), A(240)), 26);
                        }
                        break;
                    }
                    case Look::Icon: {
                        bool const lit = item.on || pressed;
                        if (lit) {
                            drawCurvedRectFlat(m_bg, rect, itemRadius, color4(accentColor(), A(item.on ? 70 : 40)), color4(accentColor(), A(180)), 1.f);
                        }
                        else {
                            drawCurvedRectFlat(m_bg, rect, itemRadius, panelTint(A(10)), panelTint(A(30)), 1.f);
                        }
                        ccColor4F const glyph = color4(lit ? accentColor() : softTextColor(), A(255));
                        if (item.hit == Hit::Gear) {
                            drawGear(center, 7.f, glyph);
                        }
                        else if (item.hit == Hit::Expand) {
                            drawExpand(center, 4.5f, glyph);
                        }
                        else if (item.hit == Hit::Close) {
                            drawCross(center, 4.2f, glyph);
                        }
                        break;
                    }
                    default:
                        break;
                }
            }

            ccColor4F const grip = color4(softTextColor(), A(150));
            for (int line = 0; line < 3; ++line) {
                float const offset = 5.f + static_cast<float>(line) * 4.f;
                m_bg->drawSegment(CCPoint(width - 4.f, 4.f + offset), CCPoint(width - 4.f - offset, 4.f), 1.1f, grip);
            }
        }

        void fit(CCLabelBMFont* label, float maxWidth) {
            if (!label) {
                return;
            }
            float const labelWidth = label->getContentSize().width * label->getScale();
            if (labelWidth > maxWidth && labelWidth > 0.f) {
                label->setScale(label->getScale() * maxWidth / labelWidth);
            }
        }

        CCLabelBMFont* addLabel(std::string const& text, bool display, float scale, ccColor3B color, CCPoint const& position, bool leftAligned, float maxWidth) {
            auto* label = makeLabel(text, display, scale / std::max(0.1f, getUIFontScale()), color);
            if (!label) {
                return nullptr;
            }
            label->setOpacity(static_cast<GLubyte>(255.f * m_opacity));
            fit(label, maxWidth);
            label->setAnchorPoint(CCPoint(leftAligned ? 0.f : 0.5f, 0.5f));
            label->setPosition(position);
            m_content->addChild(label);
            return label;
        }

        void buildLabels() {
            if (!m_content) {
                return;
            }
            m_content->removeAllChildrenWithCleanup(true);
            float const headerY = m_height - MINI_HEADER * 0.5f;
            if (auto* mark = makeLogoMark(17.f)) {
                mark->setPosition(CCPoint(MINI_PAD + 9.f, headerY));
                mark->setOpacity(static_cast<GLubyte>(235.f * m_opacity));
                m_content->addChild(mark);
            }
            std::string title = m_page == Page::Settings
                ? tr2("settings", "ajustes")
                : miniUpper(stageLabelAt(state.stageIndex));
            addLabel(
                title, true, 0.5f,
                (m_page == Page::Modes && !state.isEnabled) ? warningColor() : onSurfaceStrong(),
                CCPoint(MINI_PAD + 24.f, headerY), true, 82.f
            );

            for (auto const& item : m_items) {
                if (item.text.empty()) {
                    continue;
                }
                CCPoint const center(item.rect.getMidX(), item.rect.getMidY());
                switch (item.look) {
                    case Look::Chip: {
                        ccColor3B color = softTextColor();
                        if (item.on) {
                            color = miniInkOn(item.warn ? warningColor() : accentColor());
                        }
                        addLabel(item.text, true, 0.42f, color, center, false, item.rect.size.width - 6.f);
                        break;
                    }
                    case Look::Toggle: {
                        addLabel(
                            item.text, true, 0.4f, item.on ? onSurfaceStrong() : softTextColor(),
                            CCPoint(item.rect.getMinX() + 21.f, center.y), true, item.rect.size.width - 26.f
                        );
                        break;
                    }
                    case Look::Button:
                        addLabel(item.text, true, 0.42f, lightSurface() ? accentColor() : secondaryColor(), center, false, item.rect.size.width - 8.f);
                        break;
                    case Look::Value:
                        addLabel(item.text, false, 0.6f, onSurfaceStrong(), center, false, item.rect.size.width - 6.f);
                        break;
                    case Look::Caption:
                        addLabel(
                            item.text, false, 0.56f, item.warn ? warningColor() : softTextColor(),
                            CCPoint(item.rect.getMinX(), center.y), item.left, item.rect.size.width
                        );
                        break;
                    default:
                        break;
                }
            }
        }

        void rebuild() {
            if (!m_root) {
                return;
            }
            m_signature = signature();
            m_opacity = miniOpacity();
            buildItems();
            m_scale = clampScale(m_scale);
            clampTopLeft();
            drawBackground();
            buildLabels();
            applyTransform();
        }

        void act(Hit hit, int index) {
            auto* mod = Mod::get();
            switch (hit) {
                case Hit::Stage:
                    playUiSound("afterflow-ui-tap.wav");
                    setStageIndex(index);
                    refresh();
                    break;
                case Hit::Orb:
                    playUiSound("afterflow-ui-tap.wav");
                    setOrbBufferEnabled(!state.orbBufferEnabled);
                    rebuild();
                    break;
                case Hit::Spam:
                    playUiSound("afterflow-ui-tap.wav");
                    spamToggle();
                    rebuild();
                    break;
                case Hit::Gear:
                    playUiSound("afterflow-ui-tab.wav");
                    m_page = m_page == Page::Modes ? Page::Settings : Page::Modes;
                    rebuild();
                    refreshBackdrop();
                    break;
                case Hit::Expand: {
                    Ref<AfterflowOverlay> owner = m_owner;
                    if (owner) {
                        owner->openPanel();
                    }
                    break;
                }
                case Hit::Close: {
                    playUiSound("afterflow-ui-close.wav");
                    mod->setSettingValue<bool>(MINI_MODE_KEY, false);
                    if (m_owner) {
                        m_owner->syncMini();
                    }
                    break;
                }
                case Hit::Style: {
                    playUiSound("afterflow-ui-tap.wav");
                    int const next = (miniStyleIndex() + 1) % 3;
                    mod->setSettingValue<bool>("potato-mode", next == 2);
                    if (next != 2) {
                        mod->setSettingValue<bool>("ui-glass", next == 1);
                    }
                    if (next == 1) {
                        glass::captureBackdrop(this);
                    }
                    say("style: {}", next == 2 ? "potato" : (next == 1 ? "glass" : "classic"));
                    if (m_owner) {
                        m_owner->rebuildDeck();
                    }
                    rebuild();
                    refreshBackdrop();
                    break;
                }
                case Hit::Theme: {
                    if (index < 0 || index >= THEME_COUNT) {
                        break;
                    }
                    playUiSound("afterflow-ui-tap.wav");
                    auto const& theme = THEMES[index];
                    mod->setSettingValue<ccColor3B>("ui-primary-color", hexColor(theme.primary));
                    mod->setSettingValue<ccColor3B>("ui-secondary-color", hexColor(theme.secondary));
                    mod->setSettingValue<ccColor3B>("ui-surface-color", hexColor(theme.surface));
                    mod->setSettingValue<ccColor3B>("ui-text-color", hexColor(theme.text));
                    if (m_owner) {
                        m_owner->rebuildDeck();
                    }
                    rebuild();
                    refreshBackdrop();
                    break;
                }
                case Hit::SizeDown:
                case Hit::SizeUp: {
                    playUiSound("afterflow-ui-tap.wav");
                    float const step = hit == Hit::SizeUp ? 0.1f : -0.1f;
                    m_scale = clampScale(std::round((m_scale + step) * 10.f) / 10.f);
                    rebuild();
                    saveGeometry();
                    break;
                }
                case Hit::OpacityDown:
                case Hit::OpacityUp: {
                    playUiSound("afterflow-ui-tap.wav");
                    float const step = hit == Hit::OpacityUp ? 0.05f : -0.05f;
                    float const next = std::clamp(std::round((miniOpacity() + step) * 20.f) / 20.f, MINI_OPACITY_MIN, 1.f);
                    mod->setSettingValue<double>(MINI_OPACITY_KEY, static_cast<double>(next));
                    rebuild();
                    break;
                }
                case Hit::Language: {
                    playUiSound("afterflow-ui-tap.wav");
                    mod->setSettingValue<std::string>("ui-language", uiSpanish() ? "en" : "es");
                    if (m_owner) {
                        m_owner->rebuildDeck();
                    }
                    rebuild();
                    break;
                }
                case Hit::More: {
                    playUiSound("afterflow-ui-tap.wav");
                    if (m_owner) {
                        m_owner->openPrefsFromMini();
                    }
                    break;
                }
                default:
                    break;
            }
        }
    };

    AfterflowOverlay* AfterflowOverlay::create() {
        auto* overlay = new AfterflowOverlay();
        if (overlay && overlay->init()) {
            overlay->autorelease();
            return overlay;
        }
        delete overlay;
        return nullptr;
    }

    bool AfterflowOverlay::init() {
        if (!CCLayer::init()) {
            return false;
        }
        auto winSize = CCDirector::get()->getWinSize();
        setContentSize(winSize);
        setAnchorPoint(CCPoint(0.f, 0.f));
        setPosition(CCPoint(0.f, 0.f));
        setTouchMode(kCCTouchesOneByOne);
        setTouchPriority(-1000);
        setTouchEnabled(isMobileHost());

        m_scrim = CCLayerColor::create(ccc4(0, 0, 0, 255), winSize.width, winSize.height);
        m_scrim->setOpacity(0);
        m_scrim->setVisible(false);
        addChild(m_scrim, 0);

        m_deck = CCNodeRGBA::create();
        m_deck->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
        m_deck->setAnchorPoint(CCPoint(0.5f, 0.5f));
        m_deck->setVisible(false);
        addChild(m_deck, 1);

        buildDeck();

        addEventListener(KeyboardInputEvent(), [this](KeyboardInputData& data) {
            if (!g_stageKeyCapture) {
                return false;
            }
            if (!m_prefCapture.empty()) {
                if (data.action != KeyboardInputData::Action::Press) {
                    return true;
                }
                if (data.key == KEY_Escape) {
                    cancelPrefCapture();
                    return true;
                }
                if (data.key == KEY_Delete || data.key == KEY_Backspace) {
                    applyPrefKey(Keybind(), true);
                    return true;
                }
                if (data.key == KEY_None || data.key == KEY_Unknown) {
                    return true;
                }
                Keybind candidate(data.key, data.modifiers);
                auto ownerName = keybindOwnerName(candidate, m_prefCapture);
                if (!ownerName.empty()) {
                    say("{} is already used by {}", lowercaseText(candidate.toString()), ownerName);
                    return true;
                }
                applyPrefKey(candidate, false);
                return true;
            }
            if (data.action != KeyboardInputData::Action::Press) {
                return true;
            }
            if (data.key == KEY_Escape) {
                cancelStageKeyCapture();
                return true;
            }
            if (data.key == KEY_Delete || data.key == KEY_Backspace) {
                applyStageKey(Keybind(), true);
                return true;
            }
            if (data.key == KEY_None || data.key == KEY_Unknown) {
                return true;
            }
            Keybind candidate(data.key, data.modifiers);
            auto settingName = stageKeySetting(state.stageIndex);
            auto ownerName = keybindOwnerName(candidate, settingName);
            if (!ownerName.empty()) {
                say("{} is already used by {}", lowercaseText(candidate.toString()), ownerName);
                refresh();
                return true;
            }
            applyStageKey(candidate, false);
            return true;
        });

        m_launcher = CCNode::create();
        m_launcher->setContentSize(CCSize(68.f, 68.f));
        m_launcher->setAnchorPoint(CCPoint(0.5f, 0.5f));

        m_launcher->setVisible(false);
        addChild(m_launcher, 2);
        rebuildLauncher();

        m_mini = AfterflowMini::create(this);
        if (m_mini) {
            addChild(m_mini, 3);
        }

        layout();
        refresh();
        syncMini();
        return true;
    }

    void AfterflowOverlay::buildDeck() {
        ccColor4F none = color4(0, 0, 0, 0);

        m_shell = nullptr;
        m_stageTrack = nullptr;
        m_logHighlight = nullptr;
        m_statusBeacon = nullptr;
        m_statusLabel = nullptr;
        m_statusDetailLabel = nullptr;
        m_stageIndexLabel = nullptr;
        m_stageNameLabel = nullptr;
        m_stageDescriptionLabel = nullptr;
        m_stagePlaceholderLabel = nullptr;
        m_activityLabel = nullptr;
        m_activityCountLabel = nullptr;
        m_stageHintKeyLabel = nullptr;
        m_stageKeyLabel = nullptr;
        m_stageHintLabel = nullptr;
        m_panelHintKeyLabel = nullptr;
        m_panelHintLabel = nullptr;
        m_copyLabel = nullptr;
        m_tabBar = nullptr;
        m_logPane = nullptr;
        m_stagePane = nullptr;
        m_modeTicksPane = nullptr;
        m_fpsPane = nullptr;
        m_fpsSignature.clear();
        m_fpsBar = nullptr;
        m_fpsStatusLabel = nullptr;
        m_fpsHintLabel = nullptr;
        m_fpsDescLabel = nullptr;
        m_fpsTipLabel = nullptr;
        m_fpsResName = nullptr;
        m_fpsResValue = nullptr;
        m_fpsResGlyphs[0] = nullptr;
        m_fpsResGlyphs[1] = nullptr;
        for (int index = 0; index < FPS_CHIP_COUNT; ++index) { m_fpsChipLabels[index] = nullptr; }
        for (int index = 0; index < FPS_PRESET_COUNT; ++index) { m_fpsPresetLabels[index] = nullptr; }
        m_fpsSwitchSignature.clear();
        m_fpsSwitchBar = nullptr;
        m_fpsSwitchLabels[0] = nullptr;
        m_fpsSwitchLabels[1] = nullptr;
        m_simplePane = nullptr;
        m_simpleSignature.clear();
        m_simpleBar = nullptr;
        m_simpleMasterLabel = nullptr;
        m_simpleBulkLabels[0] = nullptr;
        m_simpleBulkLabels[1] = nullptr;
        for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) { m_simpleOptLabels[index] = nullptr; }
        for (int index = 0; index < 3; ++index) { m_simpleInfoLabels[index] = nullptr; }
        m_spamPane = nullptr;
        m_spamSignature.clear();
        m_spamBar = nullptr;
        m_spamStatusLabel = nullptr;
        m_spamHintLabel = nullptr;
        for (int index = 0; index < SPAM_CHIP_COUNT; ++index) { m_spamChipLabels[index] = nullptr; }
        for (int index = 0; index < SPAM_STEP_COUNT; ++index) {
            m_spamStepNames[index] = nullptr;
            m_spamStepValues[index] = nullptr;
            m_spamStepGlyphs[index * 2] = nullptr;
            m_spamStepGlyphs[index * 2 + 1] = nullptr;
        }
        for (int index = 0; index < SM_COUNT; ++index) {
            m_spamTileNames[index] = nullptr;
            m_spamTileStates[index] = nullptr;
            m_spamTileValues[index] = nullptr;
            m_spamTileGlyphs[index * 2] = nullptr;
            m_spamTileGlyphs[index * 2 + 1] = nullptr;
        }
        m_modeTicksBar = nullptr;
        m_modeTicksHeaderLabel = nullptr;
        m_modeTicksHintLabel = nullptr;
        m_modeTicksAutoLabel = nullptr;
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            m_modeTickNameLabels[index] = nullptr;
            m_modeTickValueLabels[index] = nullptr;
            m_modeTickIcons[index] = nullptr;
        }
        for (int index = 0; index < MODE_TICK_COUNT * 4; ++index) { m_modeTickBtnLabels[index] = nullptr; }
        m_modesPane = nullptr;
        m_toolsPane = nullptr;
        m_modesWaveLabel = nullptr;
        m_modesStageLabel = nullptr;
        m_chipBar = nullptr;
        m_stageBackButton = nullptr;
        m_stageForwardButton = nullptr;
        m_copyButton = nullptr;
        m_dismissButton = nullptr;
        m_langButton = nullptr;
        m_miniButton = nullptr;
        m_prefsButton = nullptr;
        m_helpButton = nullptr;
        m_terminalButton = nullptr;
        m_settingsHeaderLabel = nullptr;
        m_pageTitleLabel = nullptr;
        m_settingsHintLabel = nullptr;
        m_settingsBar = nullptr;
        m_themeSwatches = nullptr;
        m_glow = nullptr;
        m_modeIconContainer = nullptr;
        m_configStatusLabel = nullptr;
        m_importButton = nullptr;
        m_exportButton = nullptr;
        m_tutorialButton = nullptr;
        m_diagnosticsButton = nullptr;
        m_creditsButton = nullptr;
        m_floatToggleButton = nullptr;
        m_floatLookButton = nullptr;
        m_floatToggleLabel = nullptr;
        m_clickSoundButton = nullptr;
        m_soundLibraryButton = nullptr;
        m_clickSoundLabel = nullptr;
        m_creditsLayer = nullptr;
        m_prefsLayer = nullptr;
        m_soundLayer = nullptr;
        m_soundBarNode = nullptr;
        m_soundCellsNode = nullptr;
        m_soundDragging = false;
        m_logExpandButton = nullptr;
        m_safeModeButton = nullptr;
        m_safeModeLabel = nullptr;
        m_logLayer = nullptr;
        m_logViewTitleLabel = nullptr;
        m_logViewCountLabel = nullptr;
        m_logViewBar = nullptr;
        for (int index = 0; index < LOG_VIEW_LINE_COUNT; ++index) { m_logViewLines[index] = nullptr; }
        m_modeIcons.clear();
        for (int index = 0; index < LOG_LINE_COUNT; ++index) { m_activityLines[index] = nullptr; }
        for (int index = 0; index < STAGE_MAX_STAGES; ++index) { m_stageNameLabels[index] = nullptr; }
        for (int index = 0; index < 12; ++index) { m_tickBtnLabels[index] = nullptr; }
        for (int index = 0; index < 3; ++index) { m_tickValueLabels[index] = nullptr; }
        for (int index = 0; index < 3; ++index) { m_tickInputs[index] = nullptr; }
        m_orbNameLabel = nullptr;
        m_orbSwitchLabel = nullptr;
        m_tutorialLayer = nullptr;
        m_tutShade = nullptr;
        m_tutFx = nullptr;
        m_tutCursor = nullptr;
        m_tutProgress = nullptr;
        m_tutCard = nullptr;
        m_tutClosing = false;
        m_tabIndY = -1.f;
        m_lastAppliedTab = -1;
        m_barShown[0] = -1.f;
        m_barShown[1] = -1.f;
        m_barShown[2] = -1.f;
        m_editingRow = -1;
        m_draggingSlider = false;
        m_customAddLabel = nullptr;
        m_customRemoveLabel = nullptr;
        for (int index = 0; index < TAB_COUNT; ++index) { m_tabLabels[index] = nullptr; }
        for (int index = 0; index < CHIP_COUNT; ++index) { m_chipLabels[index] = nullptr; }
        for (int index = 0; index < 4; ++index) {
            m_stageTimingLabels[index] = nullptr;
            m_modesNameLabels[index] = nullptr;
            m_modesValueLabels[index] = nullptr;
        }
        for (int index = 0; index < 3; ++index) {
            m_toolsTitleLabels[index] = nullptr;
            m_toolsDescLabels[index] = nullptr;
        }
        m_themeCaptionLabel = nullptr;
        m_themeValueLabel = nullptr;
        for (int index = 0; index < THEME_COUNT; ++index) { m_settingsThemeLabels[index] = nullptr; }
        for (int index = 0; index < SETTINGS_CELL_COUNT; ++index) { m_settingsNameLabels[index] = nullptr; }
        for (int index = 0; index < SETTINGS_CELL_COUNT; ++index) { m_settingsValueLabels[index] = nullptr; }
        for (int index = 0; index < 4; ++index) { m_settingsStepLabels[index] = nullptr; }
        ccColor3B surface = getUISurfaceColor();
        ccColor3B shellTint = color3(
            static_cast<int>(surface.r * 0.88f),
            static_cast<int>(surface.g * 0.88f),
            static_cast<int>(surface.b * 0.92f)
        );

        m_glow = makeDrawNode();
        m_deck->addChild(m_glow, 0);
        if (getUIGlow()) {
            for (int ring = 5; ring >= 1; --ring) {
                float spread = 3.5f * static_cast<float>(ring);
                drawCurvedRect(
                    m_glow,
                    CCRect(-spread, -spread, DECK_WIDTH + spread * 2.f, DECK_HEIGHT + spread * 2.f),
                    DECK_RADIUS + spread,
                    color4(accentColor(), 3),
                    none,
                    0.f
                );
            }
        }

        m_shell = makeDrawNode();
        m_deck->addChild(m_shell, 1);
        drawCurvedRectFlat(m_shell, CCRect(-12.f, -22.f, DECK_WIDTH + 24.f, DECK_HEIGHT + 22.f), DECK_RADIUS + 6.f, color4(0, 0, 0, 72), none, 0.f);
        if (getUIGlass()) {
            drawCurvedRect(m_shell, CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT), DECK_RADIUS, color4(shellTint, 198), color4(255, 255, 255, 80), 1.f);
            drawCurvedRect(m_shell, CCRect(CONTENT_X, CARD_BOTTOM, CONTENT_WIDTH, CARD_HEIGHT), CARD_RADIUS, color4(surface, lightSurface() ? 228 : 210), panelTint(48), 1.f);
            drawCurvedRect(m_shell, CCRect(MARGIN, CARD_BOTTOM, SIDEBAR_CARD_W, SIDEBAR_CARD_TOP - CARD_BOTTOM), CARD_RADIUS, color4(surface, lightSurface() ? 228 : 210), panelTint(48), 1.f);
        }
        else {
            drawCurvedRect(m_shell, CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT), DECK_RADIUS, color4(shellTint, 252), panelTint(26), 1.f);
            drawCurvedRect(m_shell, CCRect(CONTENT_X, CARD_BOTTOM, CONTENT_WIDTH, CARD_HEIGHT), CARD_RADIUS, color4(surface, 255), panelTint(18), 1.f);
            drawCurvedRect(m_shell, CCRect(MARGIN, CARD_BOTTOM, SIDEBAR_CARD_W, SIDEBAR_CARD_TOP - CARD_BOTTOM), CARD_RADIUS, color4(surface, 255), panelTint(18), 1.f);
        }
        m_shell->drawSegment(
            CCPoint(TAB_ITEM_X + 6.f, FOOT_Y + FOOT_H + 9.f),
            CCPoint(TAB_ITEM_X + TAB_ITEM_W - 6.f, FOOT_Y + FOOT_H + 9.f),
            0.6f,
            panelTint(30)
        );

        m_tabBar = makeDrawNode();
        m_deck->addChild(m_tabBar, 2);
        for (int tabSlot = 0; tabSlot < TAB_COUNT; ++tabSlot) {
            auto slot = tabSlotRect(tabSlot);
            if (auto* tabLabel = makeLabel(tabName(m_tabOrder[tabSlot]), true, TAB_LABEL_SCALE, faintTextColor())) {
                tabLabel->setAnchorPoint(CCPoint(0.5f, 0.5f));
                tabLabel->setPosition(CCPoint(slot.getMidX(), slot.getMidY()));
                fitLabelToWidth(tabLabel, TAB_ITEM_W - 12.f);
                m_deck->addChild(tabLabel, 3);
                m_tabLabels[tabSlot] = tabLabel;
            }
        }

        if (auto* mark = makeGlowingLogo(34.f)) {
            mark->setPosition(CCPoint(MARGIN + 17.f, HEADER_Y));
            m_deck->addChild(mark, 3);
        }

        if (auto* brandName = makeBrandWordmark("after dav", 0.84f)) {
            brandName->setPosition(CCPoint(MARGIN + 42.f, HEADER_Y));
            m_deck->addChild(brandName, 3);
        }

        m_statusBeacon = makeDrawNode();
        m_deck->addChild(m_statusBeacon, 2);

        m_statusLabel = makeLabel("buffer on", false, 0.68f, lightSurface() ? softTextColor() : secondaryColor());
        m_statusLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_statusLabel->setPosition(CCPoint(CONTENT_RIGHT - 290.f, HEADER_Y));
        m_deck->addChild(m_statusLabel, 3);

        m_dismissButton = makeDeckButton(
            m_deck,
            CCRect(DISMISS_X, DISMISS_Y, DISMISS_WIDTH, DISMISS_HEIGHT),
            "x",
            false,
            true,
            0.62f
        );
        m_helpButton = makeDeckButton(m_deck, CCRect(HELP_X, HELP_Y, HELP_W, DISMISS_HEIGHT), "?", false, true, 0.62f, true);
        m_langButton = makeDeckButton(m_deck, langButtonRect(), uiSpanish() ? "EN" : "ES", false, true, 0.56f, true);
        m_prefsButton = makeDeckButton(m_deck, prefsButtonRect(), "conf", false, true, 0.56f, true);
        m_miniButton = makeDeckButton(m_deck, miniButtonRect(), "mini", false, true, 0.56f, true);

        m_logHighlight = makeDrawNode();
        m_deck->addChild(m_logHighlight, 1);

        m_activityLabel = makeLabel("log", true, 0.68f, logTextColor());
        m_activityLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_activityLabel->setPosition(CCPoint(LOG_X + 22.f, LOG_HEADER_Y));
        m_deck->addChild(m_activityLabel, 3);

        float activityWidth = m_activityLabel->getContentSize().width * m_activityLabel->getScale();
        m_activityCountLabel = makeLabel("/ 0 events", false, 0.62f, softTextColor());
        m_activityCountLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_activityCountLabel->setPosition(CCPoint(LOG_X + 22.f + activityWidth + 10.f, LOG_HEADER_Y));
        m_deck->addChild(m_activityCountLabel, 3);

        m_copyButton = makeDeckButton(
            m_deck,
            CCRect(COPY_X, COPY_Y, COPY_WIDTH, COPY_HEIGHT),
            "copy",
            false,
            false,
            0.60f
        );
        m_copyLabel = childByType<CCLabelBMFont>(m_copyButton);

        m_logExpandButton = makeDeckButton(m_deck, logExpandRect(), "expand", false, false, 0.44f);
        if (m_logExpandButton) {
            if (auto* label = childByType<CCLabelBMFont>(m_logExpandButton)) {
                fitLabelToWidth(label, LOG_EXPAND_WIDTH - 16.f);
            }
        }

        m_safeModeButton = makeToggleButton(m_deck, safeModeRect(), safeModeText(), &m_safeModeLabel, safeModeOn());
        if (m_safeModeLabel) {
            locSet(m_safeModeLabel, safeModeText());
            m_safeModeLabel->setScale(SETTINGS_BUTTON_SCALE * 1.45f);
            fitLabelToWidth(m_safeModeLabel, SAFE_MODE_WIDTH - 16.f);
        }
        styleSafeModeButton(m_safeModeButton, m_safeModeLabel, safeModeOn());

        for (int index = 0; index < LOG_LINE_COUNT; ++index) {
            auto* line = makeLabel("", false, 0.96f, logTextColor());
            line->setAnchorPoint(CCPoint(0.f, 0.5f));
            line->setPosition(CCPoint(LOG_X + 22.f, LOG_LINE_START_Y - static_cast<float>(index) * LOG_LINE_STEP));
            m_deck->addChild(line, 3);
            m_activityLines[index] = line;
        }

        m_stageNameLabel = makeLabel("tight", true, 0.62f, onSurfaceStrong());
        m_stageNameLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_stageNameLabel->setPosition(CCPoint(LOG_X + 22.f, STAGE_NAME_Y));
        m_deck->addChild(m_stageNameLabel, 3);

        m_stageIndexLabel = makeLabel("01/08", true, 0.58f, accentColor());
        m_stageIndexLabel->setAnchorPoint(CCPoint(1.f, 0.5f));
        m_stageIndexLabel->setPosition(CCPoint(CONTENT_RIGHT - 22.f, STAGE_NAME_Y));
        m_deck->addChild(m_stageIndexLabel, 3);

        m_stageDescriptionLabel = makeLabel("", false, 0.74f, softTextColor());
        m_stageDescriptionLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_stageDescriptionLabel->setPosition(CCPoint(LOG_X + 22.f, STAGE_META_Y));
        m_deck->addChild(m_stageDescriptionLabel, 3);

        m_stageTrack = makeDrawNode();
        m_deck->addChild(m_stageTrack, 1);
        for (int index = 0; index < stageTotalCount() && index < STAGE_MAX_STAGES; ++index) {
            auto cell = stageCellRect(index);
            auto* nameLabel = makeLabel(stageLabelAt(index), false, 0.58f, softTextColor());
            if (!nameLabel) {
                continue;
            }
            float natural = nameLabel->getContentSize().width * nameLabel->getScale();
            if (natural > cell.size.width - 8.f && natural > 0.f) {
                nameLabel->setScale(nameLabel->getScale() * (cell.size.width - 8.f) / natural);
            }
            nameLabel->setPosition(CCPoint(cell.getMidX(), STAGE_LABEL_Y));
            m_deck->addChild(nameLabel, 3);
            m_stageNameLabels[index] = nameLabel;
        }

        if (auto* allLabel = makeLabel("all modes", false, 0.66f, softTextColor())) {
            fitLabelToWidth(allLabel, TICK_LABEL_MAX_WIDTH);
            allLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            allLabel->setPosition(CCPoint(LOG_X + 22.f, STAGE_TIMING_ALL_Y));
            m_deck->addChild(allLabel, 3);
            m_stageTimingLabels[0] = allLabel;
        }
        if (auto* waveLabel = makeLabel("wave", false, 0.66f, softTextColor())) {
            fitLabelToWidth(waveLabel, TICK_LABEL_MAX_WIDTH);
            waveLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            waveLabel->setPosition(CCPoint(LOG_X + 22.f, STAGE_TIMING_WAVE_Y));
            m_deck->addChild(waveLabel, 3);
            m_stageTimingLabels[1] = waveLabel;
        }
        if (auto* hint = makeLabel("tap a stage above to apply it", false, 0.60f, faintTextColor())) {
            hint->setAnchorPoint(CCPoint(0.f, 0.5f));
            hint->setPosition(CCPoint(LOG_X + 22.f, STAGE_HINT_Y));
            m_deck->addChild(hint, 3);
            m_stageTimingLabels[2] = hint;
        }
        if (auto* gainLabel = makeLabel("advantage 0.00s", false, 0.72f, ccColor3B{ 255, 205, 70 })) {
            gainLabel->setAnchorPoint(CCPoint(1.f, 0.5f));
            gainLabel->setPosition(CCPoint(CONTENT_RIGHT - 22.f, STAGE_HINT_Y));
            m_deck->addChild(gainLabel, 4);
            m_stageTimingLabels[3] = gainLabel;
        }
        if (!isMobileHost()) {
            if (auto* keyLabel = makeLabel("key unbound", false, 0.58f, accentColor())) {
                auto keyRect = stageKeyRect();
                fitLabelToWidth(keyLabel, keyRect.size.width - 16.f);
                keyLabel->setPosition(CCPoint(keyRect.getMidX(), keyRect.getMidY()));
                m_deck->addChild(keyLabel, 3);
                m_stageKeyLabel = keyLabel;
            }
        }

        if (auto* orbLabel = makeLabel("orb buffer", false, 0.66f, ccColor3B{ 255, 205, 70 })) {
            fitLabelToWidth(orbLabel, 52.f);
            orbLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            orbLabel->setPosition(CCPoint(orbSwitchRect().getMaxX() + 7.f, STAGE_TIMING_ORB_Y));
            m_deck->addChild(orbLabel, 4);
            m_orbNameLabel = orbLabel;
        }
        if (auto* switchLabel = makeLabel("off", true, 0.40f, softTextColor())) {
            switchLabel->setPosition(CCPoint(orbSwitchRect().getMidX(), STAGE_TIMING_ORB_Y));
            m_deck->addChild(switchLabel, 4);
            m_orbSwitchLabel = switchLabel;
        }

        for (int row = 0; row < 3; ++row) {
            auto valueRect = tickValueRect(row);
            if (auto* valueLabel = makeLabel("0t", true, 0.62f, onSurfaceStrong())) {
                valueLabel->setPosition(CCPoint(valueRect.getMidX(), valueRect.getMidY()));
                m_deck->addChild(valueLabel, 3);
                m_tickValueLabels[row] = valueLabel;
            }
            if (auto* tickInput = TextInput::create(TICK_VALUE_W - 6.f, "ticks")) {
                tickInput->setFilter("0123456789");
                tickInput->setMaxCharCount(3);
                tickInput->setPosition(CCPoint(valueRect.getMidX(), valueRect.getMidY()));
                tickInput->setVisible(false);
                tickInput->setCallback([this, row](std::string const& text) {
                    this->onTickInput(row, text);
                });
                m_deck->addChild(tickInput, 4);
                m_tickInputs[row] = tickInput;
            }
            static char const* glyphs[4] = { "-5", "-1", "+1", "+5" };
            for (int which = 0; which < 4; ++which) {
                auto buttonRect = tickButtonRect(row, which);
                if (auto* glyph = makeLabel(glyphs[which], false, 0.62f, accentColor())) {
                    fitLabelToWidth(glyph, TICK_BTN_W - 8.f);
                    glyph->setPosition(CCPoint(buttonRect.getMidX(), buttonRect.getMidY()));
                    m_deck->addChild(glyph, 3);
                    m_tickBtnLabels[row * 4 + which] = glyph;
                }
            }
        }
        if (auto* addLabel = makeLabel("+ custom", false, 0.62f, accentColor())) {
            auto addRect = customAddRect();
            fitLabelToWidth(addLabel, addRect.size.width - 12.f);
            addLabel->setPosition(CCPoint(addRect.getMidX(), addRect.getMidY()));
            m_deck->addChild(addLabel, 3);
            m_customAddLabel = addLabel;
        }
        if (auto* removeLabel = makeLabel("remove", false, 0.62f, warningColor())) {
            auto removeRect = customRemoveRect();
            fitLabelToWidth(removeLabel, removeRect.size.width - 12.f);
            removeLabel->setPosition(CCPoint(removeRect.getMidX(), removeRect.getMidY()));
            m_deck->addChild(removeLabel, 3);
            m_customRemoveLabel = removeLabel;
        }

        m_settingsHeaderLabel = makeLabel("appearance", true, 0.58f, faintTextColor());
        m_settingsHeaderLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_settingsHeaderLabel->setPosition(CCPoint(LOG_X + 22.f, SETTINGS_HEADER_Y));
        m_deck->addChild(m_settingsHeaderLabel, 3);

        m_pageTitleLabel = makeLabel("log", true, PAGE_TITLE_SCALE, faintTextColor());
        m_pageTitleLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
        m_pageTitleLabel->setPosition(CCPoint(LOG_X + 22.f, SETTINGS_HEADER_Y));
        fitLabelToWidth(m_pageTitleLabel, TAB_IND_WIDTH);
        m_deck->addChild(m_pageTitleLabel, 3);

        m_settingsBar = makeDrawNode();
        m_deck->addChild(m_settingsBar, 1);
        for (int cell = 0; cell < SETTINGS_CELL_COUNT; ++cell) {
            drawCurvedRect(m_settingsBar, settingsCellRect(cell), 14.f, panelTint(13), panelTint(30), 1.f);
        }
        for (int cell = 1; cell < SETTINGS_STEP_CELL_COUNT; ++cell) {
            for (int which = 0; which < 2; ++which) {
                drawCurvedRect(m_settingsBar, settingsStepRect(cell, which == 1), 10.f, panelTint(16), panelTint(34), 1.f);
            }
        }

        drawCurvedRectFlat(m_settingsBar, CCRect(CONTENT_X + 20.f, SETTINGS_DIVIDER_TOP, CONTENT_WIDTH - 40.f, 1.f), 0.5f, panelTint(18), panelTint(18), 0.f);
        drawCurvedRectFlat(m_settingsBar, CCRect(CONTENT_X + 20.f, SETTINGS_DIVIDER_BOTTOM, CONTENT_WIDTH - 40.f, 1.f), 0.5f, panelTint(18), panelTint(18), 0.f);

        if (auto* themeLabel = makeLabel("theme", true, SETTINGS_CAPTION_SCALE, faintTextColor())) {
            themeLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            themeLabel->setPosition(CCPoint(CONTENT_X + 20.f, THEME_LABEL_Y));
            m_deck->addChild(themeLabel, 3);
            m_themeCaptionLabel = themeLabel;
        }
        if (auto* themeName = makeLabel("", false, SETTINGS_VALUE_SCALE, accentColor())) {
            themeName->setAnchorPoint(CCPoint(1.f, 0.5f));
            themeName->setPosition(CCPoint(CONTENT_RIGHT - 20.f, THEME_LABEL_Y));
            m_deck->addChild(themeName, 3);
            m_themeValueLabel = themeName;
        }

        m_themeSwatches = makeDrawNode();
        m_deck->addChild(m_themeSwatches, 1);
        ccColor3B currentPrimary = getUIPrimaryColor();
        for (int index = 0; index < THEME_COUNT; ++index) {
            auto rect = swatchRect(index);
            CCPoint const center(rect.getMidX(), rect.getMidY());
            ccColor3B themePrimary = hexColor(THEMES[index].primary);
            bool selected = themePrimary.r == currentPrimary.r
                && themePrimary.g == currentPrimary.g
                && themePrimary.b == currentPrimary.b;
            m_themeSwatches->drawCircle(center, SWATCH_RADIUS, color4(themePrimary, 255), 1.f, panelTint(52), 28);
            if (selected) {
                m_themeSwatches->drawCircle(center, SWATCH_RADIUS + 3.f, color4(0, 0, 0, 0), 2.f, color4(accentColor(), 240), 32);
            }
        }

        char const* settingsNames[SETTINGS_CELL_COUNT] = { "glow", "panel", "font", "style" };
        for (int cell = 0; cell < SETTINGS_CELL_COUNT; ++cell) {
            auto rect = settingsCellRect(cell);
            if (auto* name = makeLabel(settingsNames[cell], false, SETTINGS_NAME_SCALE, softTextColor())) {
                name->setAnchorPoint(CCPoint(0.f, 0.5f));
                name->setPosition(CCPoint(rect.getMinX() + 16.f, rect.getMidY()));
                m_deck->addChild(name, 3);
                m_settingsNameLabels[cell] = name;
            }
            float const valueRight = (cell == 1 || cell == 2)
                ? settingsStepRect(cell, false).getMinX() - 10.f
                : rect.getMaxX() - 16.f;
            if (auto* value = makeLabel("", false, SETTINGS_VALUE_SCALE, logTextColor())) {
                value->setAnchorPoint(CCPoint(1.f, 0.5f));
                value->setPosition(CCPoint(valueRight, rect.getMidY()));
                m_deck->addChild(value, 3);
                m_settingsValueLabels[cell] = value;
            }
        }
        for (int cell = 1; cell < SETTINGS_STEP_CELL_COUNT; ++cell) {
            for (int which = 0; which < 2; ++which) {
                auto rect = settingsStepRect(cell, which == 1);
                if (auto* glyph = makeLabel(which == 1 ? "+" : "-", false, SETTINGS_STEP_SCALE, softTextColor())) {
                    glyph->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                    m_deck->addChild(glyph, 3);
                    m_settingsStepLabels[(cell - 1) * 2 + which] = glyph;
                }
            }
        }

        m_importButton = makeDeckButton(m_deck, configButtonRect(0), "import", false, false, SETTINGS_BUTTON_SCALE);
        m_exportButton = makeDeckButton(m_deck, configButtonRect(1), "export", false, false, SETTINGS_BUTTON_SCALE);
        m_tutorialButton = makeDeckButton(m_deck, configButtonRect(2), "tutorial", false, false, SETTINGS_BUTTON_SCALE, true);
        m_diagnosticsButton = makeDeckButton(m_deck, configButtonRect(3), "diagnostics", false, false, SETTINGS_BUTTON_SCALE);
        if (m_diagnosticsButton) {
            if (auto* label = childByType<CCLabelBMFont>(m_diagnosticsButton)) {
                fitLabelToWidth(label, configButtonRect(3).size.width - 12.f);
            }
        }

        m_configStatusLabel = makeLabel("", false, SETTINGS_NAME_SCALE, faintTextColor());
        m_configStatusLabel->setAnchorPoint(CCPoint(1.f, 0.5f));
        m_configStatusLabel->setPosition(CCPoint(CONTENT_RIGHT - 18.f, CONFIG_BUTTON_Y));
        m_deck->addChild(m_configStatusLabel, 3);

        m_modeTicksPane = CCNode::create();
        m_modeTicksPane->setPosition(CCPoint(0.f, 0.f));
        m_deck->addChild(m_modeTicksPane, 3);

        m_modeTicksBar = makeDrawNode();
        m_modeTicksPane->addChild(m_modeTicksBar, 1);
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            drawCurvedRect(m_modeTicksBar, modeTickCellRect(index), 7.f, panelTint(8), panelTint(34), 1.f, 0.82f);
            for (int which = 0; which < 4; ++which) {
                drawCurvedRect(
                    m_modeTicksBar,
                    modeTickStepRect(index, which),
                    6.f,
                    color4(accentColor(), 34),
                    color4(accentColor(), 130),
                    1.f
                );
            }
        }
        drawCurvedRect(m_modeTicksBar, modeTicksAutoRect(), 7.f, panelTint(10), panelTint(28), 1.f);
        if (auto* header = makeLabel("ticks per mode", true, 0.62f, logTextColor())) {
            header->setAnchorPoint(CCPoint(0.f, 0.5f));
            header->setPosition(CCPoint(LOG_X + 22.f, SETTINGS_HEADER_Y));
            m_modeTicksPane->addChild(header, 2);
            m_modeTicksHeaderLabel = header;
        }
        if (auto* hint = makeLabel("top row -5 / +5, bottom row - / +, tap the tile for auto", false, 0.58f, faintTextColor())) {
            fitLabelToWidth(hint, CONTENT_WIDTH - 44.f);
            hint->setAnchorPoint(CCPoint(0.f, 0.5f));
            hint->setPosition(CCPoint(LOG_X + 22.f, MODE_TICKS_HINT_Y));
            m_modeTicksPane->addChild(hint, 2);
            m_modeTicksHintLabel = hint;
        }

        {
            auto* manager = GameManager::get();
            int modeFrames[MODE_TICK_COUNT] = {};
            IconType modeTypes[MODE_TICK_COUNT] = {
                IconType::Cube, IconType::Ship, IconType::Ball, IconType::Ufo,
                IconType::Wave, IconType::Robot, IconType::Spider, IconType::Swing,
            };
            ccColor3B modePrimary = color3(255, 255, 255);
            ccColor3B modeSecondary = color3(255, 255, 255);
            if (manager) {
                modeFrames[0] = manager->getPlayerFrame();
                modeFrames[1] = manager->getPlayerShip();
                modeFrames[2] = manager->getPlayerBall();
                modeFrames[3] = manager->getPlayerBird();
                modeFrames[4] = manager->getPlayerDart();
                modeFrames[5] = manager->getPlayerRobot();
                modeFrames[6] = manager->getPlayerSpider();
                modeFrames[7] = manager->getPlayerSwing();
                modePrimary = manager->colorForIdx(manager->getPlayerColor());
                modeSecondary = manager->colorForIdx(manager->getPlayerColor2());
            }

            for (int index = 0; index < MODE_TICK_COUNT; ++index) {
                auto cell = modeTickCellRect(index);
                auto iconRect = modeTickIconRect(index);
                if (manager) {
                    auto* icon = SimplePlayer::create(1);
                    if (icon) {
                        icon->updatePlayerFrame(modeFrames[index], modeTypes[index]);
                        icon->setColors(modePrimary, modeSecondary);
                        icon->setScale(iconRect.size.width / 40.f);
                        icon->setPosition(CCPoint(iconRect.getMidX(), iconRect.getMidY()));
                        icon->setOpacity(150);
                        m_modeTicksPane->addChild(icon, 2);
                        m_modeTickIcons[index] = icon;
                    }
                }
                if (auto* name = makeLabel(MODE_TICK_NAMES[index], true, 0.56f, softTextColor())) {
                    fitLabelToWidth(name, MODE_TICK_TILE_W - 20.f);
                    name->setAnchorPoint(CCPoint(0.5f, 0.5f));
                    name->setPosition(CCPoint(cell.getMidX(), cell.getMaxY() - 10.f));
                    m_modeTicksPane->addChild(name, 2);
                    m_modeTickNameLabels[index] = name;
                }
                if (auto* value = makeLabel("auto", false, 0.54f, faintTextColor())) {
                    value->setAnchorPoint(CCPoint(0.5f, 0.5f));
                    value->setPosition(CCPoint(cell.getMidX(), cell.getMaxY() - 46.f));
                    m_modeTicksPane->addChild(value, 2);
                    m_modeTickValueLabels[index] = value;
                }
                static char const* stepText[4] = { "-5", "+5", "-", "+" };
                for (int which = 0; which < 4; ++which) {
                    auto stepRect = modeTickStepRect(index, which);
                    if (auto* glyph = makeLabel(stepText[which], false, 0.56f, accentColor())) {
                        fitLabelToWidth(glyph, stepRect.size.width - 6.f);
                        glyph->setPosition(CCPoint(stepRect.getMidX(), stepRect.getMidY()));
                        m_modeTicksPane->addChild(glyph, 2);
                        m_modeTickBtnLabels[index * 4 + which] = glyph;
                    }
                }
            }
        }
        if (auto* autoLabel = makeLabel("all auto", false, 0.60f, accentColor())) {
            auto rect = modeTicksAutoRect();
            fitLabelToWidth(autoLabel, rect.size.width - 12.f);
            autoLabel->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
            m_modeTicksPane->addChild(autoLabel, 2);
            m_modeTicksAutoLabel = autoLabel;
        }


        m_spamPane = CCNode::create();
        m_spamPane->setPosition(CCPoint(0.f, 0.f));
        m_deck->addChild(m_spamPane, 3);
        m_spamBar = makeDrawNode();
        m_spamPane->addChild(m_spamBar, 1);
        if (auto* status = makeLabel("idle", false, 0.58f, faintTextColor())) {
            status->setAnchorPoint(CCPoint(1.f, 0.5f));
            status->setPosition(CCPoint(CONTENT_RIGHT - 22.f, SETTINGS_HEADER_Y));
            m_spamPane->addChild(status, 2);
            m_spamStatusLabel = status;
        }
        if (auto* hint = makeLabel("tap a mode to turn it on or off, - / + sets its cps", false, 0.56f, faintTextColor())) {
            fitLabelToWidth(hint, SPAM_INNER_W);
            hint->setAnchorPoint(CCPoint(0.f, 0.5f));
            hint->setPosition(CCPoint(SPAM_INNER_X + 2.f, SPAM_HINT_Y));
            m_spamPane->addChild(hint, 2);
            m_spamHintLabel = hint;
        }
        for (int index = 0; index < SPAM_CHIP_COUNT; ++index) {
            auto rect = spamChipRect(index);
            if (auto* label = makeLabel("-", false, 0.60f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_spamPane->addChild(label, 2);
                m_spamChipLabels[index] = label;
            }
        }
        for (int index = 0; index < SPAM_STEP_COUNT; ++index) {
            auto cell = spamStepCellRect(index);
            if (auto* name = makeLabel("-", false, 0.48f, faintTextColor())) {
                name->setAnchorPoint(CCPoint(0.5f, 0.5f));
                name->setPosition(CCPoint(cell.getMidX(), cell.getMaxY() + 9.f));
                m_spamPane->addChild(name, 2);
                m_spamStepNames[index] = name;
            }
            if (auto* value = makeLabel("-", true, 0.52f, onSurfaceStrong())) {
                value->setPosition(CCPoint(cell.getMidX(), cell.getMidY()));
                m_spamPane->addChild(value, 2);
                m_spamStepValues[index] = value;
            }
            for (int which = 0; which < 2; ++which) {
                auto rect = spamStepBtnRect(index, which == 1);
                if (auto* glyph = makeLabel(which == 1 ? "+" : "-", false, 0.70f, accentColor())) {
                    glyph->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                    m_spamPane->addChild(glyph, 2);
                    m_spamStepGlyphs[index * 2 + which] = glyph;
                }
            }
        }
        for (int index = 0; index < SM_COUNT; ++index) {
            auto tile = spamTileRect(index);
            if (auto* name = makeLabel(SPAM_MODE_KEYS[index], true, 0.50f, softTextColor())) {
                name->setPosition(CCPoint(tile.getMidX(), tile.getMaxY() - 13.f));
                fitLabelToWidth(name, SPAM_COL_W - 16.f);
                m_spamPane->addChild(name, 2);
                m_spamTileNames[index] = name;
            }
            if (auto* stateLabel = makeLabel("off", false, 0.46f, faintTextColor())) {
                stateLabel->setPosition(CCPoint(tile.getMidX(), tile.getMaxY() - 30.f));
                m_spamPane->addChild(stateLabel, 2);
                m_spamTileStates[index] = stateLabel;
            }
            auto mid = spamTileBtnRect(index, false);
            if (auto* value = makeLabel("10 cps", false, 0.54f, onSurfaceStrong())) {
                value->setPosition(CCPoint(tile.getMidX(), mid.getMidY()));
                m_spamPane->addChild(value, 2);
                m_spamTileValues[index] = value;
            }
            for (int which = 0; which < 2; ++which) {
                auto rect = spamTileBtnRect(index, which == 1);
                if (auto* glyph = makeLabel(which == 1 ? "+" : "-", false, 0.62f, accentColor())) {
                    glyph->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                    m_spamPane->addChild(glyph, 2);
                    m_spamTileGlyphs[index * 2 + which] = glyph;
                }
            }
        }

        m_fpsPane = CCNode::create();
        m_fpsPane->setPosition(CCPoint(0.f, 0.f));
        m_deck->addChild(m_fpsPane, 3);
        m_fpsBar = makeDrawNode();
        m_fpsPane->addChild(m_fpsBar, 1);
        if (auto* status = makeLabel("-", false, 0.58f, faintTextColor())) {
            status->setAnchorPoint(CCPoint(1.f, 0.5f));
            status->setPosition(CCPoint(CONTENT_RIGHT - 22.f, SETTINGS_HEADER_Y));
            m_fpsPane->addChild(status, 2);
            m_fpsStatusLabel = status;
        }
        if (auto* desc = makeLabel("-", false, 0.44f, softTextColor())) {
            desc->setAnchorPoint(CCPoint(0.f, 0.5f));
            desc->setPosition(CCPoint(SPAM_INNER_X + 2.f, FPS_DESC_Y));
            m_fpsPane->addChild(desc, 2);
            m_fpsDescLabel = desc;
        }
        if (auto* tip = makeLabel("-", false, 0.44f, faintTextColor())) {
            tip->setAnchorPoint(CCPoint(0.f, 0.5f));
            tip->setPosition(CCPoint(SPAM_INNER_X + 2.f, FPS_TIP_Y));
            m_fpsPane->addChild(tip, 2);
            m_fpsTipLabel = tip;
        }
        if (auto* hint = makeLabel("pick a render mode, set the resolution with - / + or tap a preset", false, 0.44f, faintTextColor())) {
            fitLabelToWidth(hint, SPAM_INNER_W);
            hint->setAnchorPoint(CCPoint(0.f, 0.5f));
            hint->setPosition(CCPoint(SPAM_INNER_X + 2.f, FPS_HINT_Y));
            m_fpsPane->addChild(hint, 2);
            m_fpsHintLabel = hint;
        }
        for (int index = 0; index < FPS_CHIP_COUNT; ++index) {
            auto rect = fpsChipRect(index);
            if (auto* label = makeLabel("-", false, 0.60f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_fpsPane->addChild(label, 2);
                m_fpsChipLabels[index] = label;
            }
        }
        {
            auto cell = fpsResRect();
            if (auto* name = makeLabel("resolution", false, 0.48f, faintTextColor())) {
                name->setPosition(CCPoint(cell.getMidX(), cell.getMaxY() + 12.f));
                m_fpsPane->addChild(name, 2);
                m_fpsResName = name;
            }
            if (auto* value = makeLabel("-", true, 0.52f, onSurfaceStrong())) {
                value->setPosition(CCPoint(cell.getMidX(), cell.getMidY()));
                m_fpsPane->addChild(value, 2);
                m_fpsResValue = value;
            }
            for (int which = 0; which < 2; ++which) {
                auto rect = fpsResBtnRect(which == 1);
                if (auto* glyph = makeLabel(which == 1 ? "+" : "-", false, 0.70f, accentColor())) {
                    glyph->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                    m_fpsPane->addChild(glyph, 2);
                    m_fpsResGlyphs[which] = glyph;
                }
            }
        }
        for (int index = 0; index < FPS_PRESET_COUNT; ++index) {
            auto rect = fpsPresetRect(index);
            if (auto* label = makeLabel(fmt::format("{}%", FPS_PRESETS[index]), false, 0.60f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_fpsPane->addChild(label, 2);
                m_fpsPresetLabels[index] = label;
            }
        }
        if (m_fpsHintLabel) {
            m_fpsHintLabel->setVisible(false);
        }
        m_fpsSwitchBar = makeDrawNode();
        m_fpsPane->addChild(m_fpsSwitchBar, 1);
        for (int index = 0; index < 2; ++index) {
            auto rect = fpsSwitchRect(index);
            if (auto* label = makeLabel("-", false, 0.56f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_fpsPane->addChild(label, 2);
                m_fpsSwitchLabels[index] = label;
            }
        }
        m_simplePane = CCNode::create();
        m_simplePane->setPosition(CCPoint(0.f, 0.f));
        m_simplePane->setVisible(false);
        m_fpsPane->addChild(m_simplePane, 1);
        m_simpleBar = makeDrawNode();
        m_simplePane->addChild(m_simpleBar, 1);
        if (auto* label = makeLabel("-", false, 0.62f, softTextColor())) {
            auto rect = simpleMasterRect();
            label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
            m_simplePane->addChild(label, 2);
            m_simpleMasterLabel = label;
        }
        for (int which = 0; which < 2; ++which) {
            auto rect = simpleBulkRect(which);
            if (auto* label = makeLabel("-", false, 0.56f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_simplePane->addChild(label, 2);
                m_simpleBulkLabels[which] = label;
            }
        }
        for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) {
            auto rect = simpleOptRect(index);
            if (auto* label = makeLabel("-", false, 0.56f, softTextColor())) {
                label->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
                m_simplePane->addChild(label, 2);
                m_simpleOptLabels[index] = label;
            }
        }
        for (int index = 0; index < 3; ++index) {
            if (auto* label = makeLabel("-", false, 0.44f, index == 0 ? softTextColor() : faintTextColor())) {
                label->setAnchorPoint(CCPoint(0.f, 0.5f));
                label->setPosition(CCPoint(SPAM_INNER_X + 2.f, SIMPLE_INFO_Y[index]));
                m_simplePane->addChild(label, 2);
                m_simpleInfoLabels[index] = label;
            }
        }

        {
            auto rect = creditsRect();
            auto* button = CCNode::create();
            button->setContentSize(CCSize(rect.size.width, rect.size.height));
            button->setAnchorPoint(CCPoint(0.5f, 0.5f));
            button->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
            auto* back = makeDrawNode();
            drawCurvedRect(back, CCRect(0.f, 0.f, rect.size.width, rect.size.height), 6.f, panelTint(6), panelTint(18), 1.f);
            button->addChild(back);
            if (auto* label = makeLabel("credits", false, SETTINGS_BUTTON_SCALE, softTextColor())) {
                label->setPosition(CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f));
                fitLabelToWidth(label, rect.size.width - 10.f);
                button->addChild(label);
            }
            m_deck->addChild(button, 4);
            m_creditsButton = button;
        }

        auto const makeHeaderButton = [this](CCRect const& rect, char const* text, CCLabelBMFont** labelOut, bool on) -> CCNode* {
            auto* button = CCNode::create();
            button->setContentSize(CCSize(rect.size.width, rect.size.height));
            button->setAnchorPoint(CCPoint(0.5f, 0.5f));
            button->setPosition(CCPoint(rect.getMidX(), rect.getMidY()));
            auto* back = makeDrawNode();
            button->addChild(back, 0, HEADER_BACK_TAG);
            CCLabelBMFont* made = nullptr;
            if (auto* label = makeLabel(text, false, SETTINGS_BUTTON_SCALE, softTextColor())) {
                label->setPosition(CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f));
                fitLabelToWidth(label, rect.size.width - 14.f);
                button->addChild(label, 1);
                made = label;
                if (labelOut) {
                    *labelOut = label;
                }
            }
            m_deck->addChild(button, 4);
            styleHeaderButton(button, made, on);
            return button;
        };
        m_clickSoundButton = makeHeaderButton(clickSoundRect(), clickSoundText(), &m_clickSoundLabel, clickSoundOn());
        m_soundLibraryButton = makeHeaderButton(soundLibraryRect(), "sounds", nullptr, false);
        if (isMobileHost()) {
            m_floatToggleButton = makeHeaderButton(floatToggleRect(), floatToggleText(), &m_floatToggleLabel, showFloatingLauncher());
            m_floatLookButton = makeHeaderButton(floatLookRect(), "button look", nullptr, false);
        }

        applyTab();
        buildTutorialLayer();
    }

    void AfterflowOverlay::rebuildDeck() {
        if (!m_deck) {
            return;
        }
        endTickEdit();
        m_pressedTarget = HitTarget::None;
        m_pressedNode = nullptr;
        m_creditsLayer = nullptr;
        m_prefsLayer = nullptr;
        m_soundLayer = nullptr;
        m_soundBarNode = nullptr;
        m_soundCellsNode = nullptr;
        m_soundDragging = false;
        m_logLayer = nullptr;
        m_deck->removeAllChildrenWithCleanup(true);
        buildDeck();
        rebuildLauncher();
        layout();
        refresh();
        if (m_isOpen) {
            m_deck->setVisible(true);
        }
    }

    void AfterflowOverlay::layout() {
        auto winSize = CCDirector::get()->getWinSize();
        setContentSize(winSize);
        if (m_scrim) {
            m_scrim->changeWidthAndHeight(winSize.width, winSize.height);
        }

        auto safeArea = geode::utils::getSafeAreaRect();
        if (safeArea.size.width <= 1.f || safeArea.size.height <= 1.f) {
            safeArea = CCRect(0.f, 0.f, winSize.width, winSize.height);
        }
        m_safeArea = safeArea;

        bool const mobile = isMobileHost();
        float const fitMargin = mobile ? 1.0f : 0.98f;
        float const comfortCap = mobile ? 1.f : 0.94f;
        float fitScale = std::min(fitMargin * safeArea.size.width / DECK_WIDTH, fitMargin * safeArea.size.height / DECK_HEIGHT);
        float comfortableScale = std::min(fitScale, comfortCap);
        m_deckScale = std::min(std::max(comfortableScale * getUIPanelScale(), 0.2f), fitScale);
        m_deck->setScale(m_deckScale);
        m_deck->setPosition(CCPoint(safeArea.getMidX(), safeArea.getMidY()));

        m_launcherScale = std::clamp(getUIPanelScale(), 0.75f, 1.25f) * launcherSize();
        if (m_launcher) {
            m_launcher->setScale(m_isDraggingLauncher ? m_launcherScale * 1.08f : m_launcherScale);
        }

        auto const area = buttonArea(safeArea);
        double savedX = Mod::get()->getSavedValue<double>("ui-button-x", -1.0);
        double savedY = Mod::get()->getSavedValue<double>("ui-button-y", -1.0);
        if (savedX >= 0.0 && savedX <= 1.0 && savedY >= 0.0 && savedY <= 1.0) {
            m_launcherPosition = CCPoint(
                area.getMinX() + static_cast<float>(savedX) * area.size.width,
                area.getMinY() + static_cast<float>(savedY) * area.size.height
            );
        }
        else {
            m_launcherPosition = defaultLauncherPosition();
        }
        m_launcherPosition = clampLauncherPosition(m_launcherPosition);
        if (m_launcher) {
            m_launcher->setPosition(m_launcherPosition);
        }
    }

    void AfterflowOverlay::rebuildLauncher() {
        if (!m_launcher) {
            return;
        }
        m_launcher->removeAllChildrenWithCleanup(true);
        m_launcherGlass = nullptr;
        if (isMobileHost() && Mod::get()->getSettingValue<bool>("mobile-hide-pause-button")) {
            return;
        }
        if (getLauncherGlass()) {
            m_launcherGlass = makeDrawNode();
            if (m_launcherGlass) {
                m_launcher->addChild(m_launcherGlass, 0);
                redrawLauncherGlass();
            }
            ccColor3B const markColor = launcherColor();
            if (auto* mark = makeLogoMark(36.f, &markColor)) {
                mark->setPosition(CCPoint(34.f, 34.f));
                mark->setOpacity(static_cast<GLubyte>(215.f * launcherOpacity()));
                m_launcher->addChild(mark, 1);
            }
        }
        else {
            ccColor3B const markColor = launcherColor();
            if (auto* launcherGlowNode = makeGlowingLogo(56.f, launcherOpacity(), &markColor, launcherGlow())) {
                launcherGlowNode->setPosition(CCPoint(34.f, 34.f));
                m_launcher->addChild(launcherGlowNode);
            }
        }
    }

    void AfterflowOverlay::redrawLauncherGlass() {
        if (!m_launcherGlass) {
            return;
        }
        auto* manager = GameManager::get();
        bool const inLevel = manager && manager->m_playLayer;
        m_launcherGlassLive = !inLevel && glass::ensurePrograms();
        drawLauncherGlass(m_launcherGlass, CCRect(3.f, 3.f, 62.f, 62.f), m_launcherGlassLive, launcherOpacity(), launcherColor());
    }

    void AfterflowOverlay::launcherGlassTick(float) {
        if (!isMobileHost() || !m_launcher || !m_launcher->isVisible() || m_isOpen || !m_launcherGlass || !getLauncherGlass()) {
            return;
        }
        auto* manager = GameManager::get();
        bool const inLevel = manager && manager->m_playLayer;
        bool const wantLive = !inLevel && glass::ensurePrograms();
        if (wantLive != m_launcherGlassLive) {
            redrawLauncherGlass();
        }
        if (wantLive) {
            auto* cocosDirector = CCDirector::get();
            double const interval = cocosDirector->getAnimationInterval();
            bool const slowFrame = interval > 0.0 && cocosDirector->getDeltaTime() > interval * 1.4 && glass::ready();
            if (!slowFrame) {
                glass::captureBackdrop(this, true);
            }
        }
    }

    void AfterflowOverlay::launcherHoldTick(float) {
        if (!m_isDraggingLauncher || m_launcherMoved || !m_launcher) {
            return;
        }
        m_launcherLongPressed = true;
        if (potatoMode()) {
            say("potato mode keeps the floating button glass off");
            return;
        }
        bool const glassOn = !getLauncherGlass();
        Mod::get()->setSettingValue<bool>("mobile-launcher-glass", glassOn);
        rebuildLauncher();
        if (glassOn) {
            glass::captureBackdrop(this, true);
        }
        m_launcher->stopAllActions();
        m_launcher->runAction(CCSequence::create(
            CCScaleTo::create(0.07f, m_launcherScale * 1.22f),
            CCScaleTo::create(0.12f, m_launcherScale * 1.08f),
            nullptr
        ));
        say("floating button glass {}", glassOn ? "on" : "off");
    }

    CCPoint AfterflowOverlay::defaultLauncherPosition() const {
        return CCPoint(m_safeArea.getMaxX() - 44.f, m_safeArea.getMaxY() - 104.f);
    }

    CCPoint AfterflowOverlay::clampLauncherPosition(CCPoint const& position) const {
        auto const area = buttonArea(m_safeArea);
        float const margin = 34.f * m_launcherScale + (longPhoneMode() ? 0.f : 2.f);
        float minX = area.getMinX() + margin;
        float maxX = area.getMaxX() - margin;
        float minY = area.getMinY() + margin;
        float maxY = area.getMaxY() - margin;
        if (maxX < minX) {
            minX = maxX = area.getMidX();
        }
        if (maxY < minY) {
            minY = maxY = area.getMidY();
        }
        return CCPoint(std::clamp(position.x, minX, maxX), std::clamp(position.y, minY, maxY));
    }

    void AfterflowOverlay::saveLauncherPosition() {
        auto const area = buttonArea(m_safeArea);
        float width = std::max(1.f, area.size.width);
        float height = std::max(1.f, area.size.height);
        double normalizedX = (m_launcherPosition.x - area.getMinX()) / width;
        double normalizedY = (m_launcherPosition.y - area.getMinY()) / height;
        Mod::get()->setSavedValue("ui-button-x", normalizedX);
        Mod::get()->setSavedValue("ui-button-y", normalizedY);
    }

    void AfterflowOverlay::applyTheme(int index) {
        if (index < 0 || index >= THEME_COUNT) {
            return;
        }
        auto const& theme = THEMES[index];
        Mod::get()->setSettingValue<ccColor3B>("ui-primary-color", hexColor(theme.primary));
        Mod::get()->setSettingValue<ccColor3B>("ui-secondary-color", hexColor(theme.secondary));
        Mod::get()->setSettingValue<ccColor3B>("ui-surface-color", hexColor(theme.surface));
        Mod::get()->setSettingValue<ccColor3B>("ui-text-color", hexColor(theme.text));
        rebuildDeck();
    }

    void AfterflowOverlay::buildCreditsLayer() {
        if (!m_deck || m_creditsLayer) {
            return;
        }
        auto const card = creditsCardRect();
        float const width = card.size.width;
        float const height = card.size.height;

        m_creditsLayer = CCNode::create();
        m_creditsLayer->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
        m_deck->addChild(m_creditsLayer, 40);

        if (auto* shade = makeDrawNode()) {
            shade->drawRect(
                CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT),
                color4(4, 5, 8, getUIGlass() ? 120 : 196),
                0.f,
                color4(0, 0, 0, 0)
            );
            m_creditsLayer->addChild(shade, 0);
        }

        auto* sheet = CCNode::create();
        sheet->setPosition(card.origin);
        m_creditsLayer->addChild(sheet, 1);

        if (auto* glow = makeDrawNode()) {
            drawCurvedRect(
                glow,
                CCRect(-5.f, -5.f, width + 10.f, height + 10.f),
                18.f,
                color4(accentColor(), 18),
                color4(0, 0, 0, 0),
                0.f
            );
            sheet->addChild(glow, 0);
        }

        if (auto* back = makeDrawNode()) {
            if (getUIGlass()) {
                drawCurvedRect(
                    back,
                    CCRect(0.f, 0.f, width, height),
                    14.f,
                    color4(getUISurfaceColor(), lightSurface() ? 228 : 210),
                    color4(accentColor(), 96),
                    1.f
                );
            }
            else {
                drawCurvedRect(
                    back,
                    CCRect(0.f, 0.f, width, height),
                    14.f,
                    color4(getUISurfaceColor(), 252),
                    color4(accentColor(), 96),
                    1.f
                );
            }
            back->drawSegment(
                CCPoint(20.f, height - 92.f),
                CCPoint(width - 20.f, height - 92.f),
                1.f,
                panelTint(24)
            );
            sheet->addChild(back, 1);
        }

        if (auto* title = makeLabel("credits", true, 0.88f, accentColor())) {
            title->setAnchorPoint(CCPoint(0.f, 0.5f));
            title->setPosition(CCPoint(22.f, height - 38.f));
            sheet->addChild(title, 2);
        }
        if (auto* subtitle = makeLabel("after dav - who put it together", false, 0.44f, faintTextColor())) {
            subtitle->setAnchorPoint(CCPoint(0.f, 0.5f));
            subtitle->setPosition(CCPoint(22.f, height - 64.f));
            sheet->addChild(subtitle, 2);
        }

        {
            auto close = creditsCloseRect();
            CCPoint local(close.getMinX() - card.getMinX(), close.getMinY() - card.getMinY());
            auto* closeBack = makeDrawNode();
            drawCurvedRect(closeBack, CCRect(0.f, 0.f, close.size.width, close.size.height), 6.f,
                panelTint(10), panelTint(34), 1.f);
            closeBack->setPosition(local);
            sheet->addChild(closeBack, 2);
            if (auto* x = makeLabel("x", false, 0.58f, softTextColor())) {
                x->setPosition(CCPoint(close.size.width * 0.5f, close.size.height * 0.5f));
                closeBack->addChild(x);
            }
        }

        struct CreditRow {
            char const* badge;
            char const* name;
            char const* role;
        };
        CreditRow const rows[5] = {
            { "pr", "prsevend", "original creator - built the mod" },
            { "da", "Dav", "modified version - changed limits and more" },
            { "br", "bare", "the liquid glass style - port of the community fork" },
            { "sa", "Sir Abraham Creakstopher the second", "baller.w21 - mobile support and a ton of stuff" },
            { "lg", "Legion", "nyxx6_1 - a ton of ideas" },
        };
        float const rowX = 20.f;
        float const rowW = width - 40.f;
        float const rowH = 54.f;
        float const rowGap = 8.f;
        float const rowBottom = 24.f;
        for (int index = 0; index < 5; ++index) {
            float const y = rowBottom + static_cast<float>(4 - index) * (rowH + rowGap);
            CCRect const rect(rowX, y, rowW, rowH);
            auto* rowBack = makeDrawNode();
            if (!rowBack) {
                continue;
            }
            bool const mine = index == 1;
            ccColor3B const davRed = color3(255, 52, 60);
            ccColor3B const davRedSoft = color3(255, 150, 152);
            ccColor3B const rowTint = mine ? davRed : softTextColor();
            if (mine) {
                drawCurvedRect(rowBack, rect, 9.f, color4(davRed, 46), color4(davRed, 230), 1.6f);
            }
            else {
                drawCurvedRect(rowBack, rect, 9.f, panelTint(8), panelTint(22), 1.f);
            }
            CCPoint const badge(rect.getMinX() + 30.f, rect.getMidY());
            rowBack->drawCircle(badge, 13.f, color4(rowTint, mine ? 70 : 30), 1.f, color4(rowTint, mine ? 255 : 150), 26);
            rowBack->drawSegment(
                CCPoint(rect.getMinX() + 0.5f, rect.getMinY() + 12.f),
                CCPoint(rect.getMinX() + 0.5f, rect.getMaxY() - 12.f),
                mine ? 3.f : 2.f,
                color4(rowTint, mine ? 255 : 120)
            );
            sheet->addChild(rowBack, 2);

            if (auto* badgeLabel = makeLabel(rows[index].badge, false, 0.42f, rowTint)) {
                badgeLabel->setPosition(badge);
                sheet->addChild(badgeLabel, 3);
            }
            if (auto* name = makeLabel(rows[index].name, false, mine ? 0.7f : 0.6f, mine ? davRed : logTextColor())) {
                name->setAnchorPoint(CCPoint(0.f, 0.5f));
                name->setPosition(CCPoint(rect.getMinX() + 56.f, rect.getMidY() + 9.f));
                fitLabelToWidth(name, rect.size.width - 76.f);
                sheet->addChild(name, 3);
            }
            if (auto* role = makeLabel(rows[index].role, false, 0.4f, mine ? davRedSoft : softTextColor())) {
                role->setAnchorPoint(CCPoint(0.f, 0.5f));
                role->setPosition(CCPoint(rect.getMinX() + 56.f, rect.getMidY() - 10.f));
                fitLabelToWidth(role, rect.size.width - 76.f);
                sheet->addChild(role, 3);
            }
        }
    }

    void AfterflowOverlay::closeCreditsLayer() {
        if (m_creditsLayer) {
            m_creditsLayer->removeFromParentAndCleanup(true);
            m_creditsLayer = nullptr;
        }
    }

    void AfterflowOverlay::closePrefsLayer() {
        if (m_prefsLayer) {
            m_prefsLayer->removeFromParentAndCleanup(true);
            m_prefsLayer = nullptr;
        }
        m_prefHits.clear();
    }

    void AfterflowOverlay::dismissPrefsLayer() {
        auto* layer = m_prefsLayer;
        m_prefsLayer = nullptr;
        m_prefHits.clear();
        dismissSheetLayer(layer);
    }

    void AfterflowOverlay::reopenPrefs(int animation) {
        closePrefsLayer();
        buildPrefsLayer(animation);
    }

    void AfterflowOverlay::beginPrefCapture(std::string const& setting) {
        if (setting.empty()) {
            return;
        }
        endTickEdit();
        restorePressed();
        m_prefCapture = setting;
        g_stageKeyCapture = true;
        say("waiting for key press...");
        reopenPrefs();
    }

    void AfterflowOverlay::cancelPrefCapture() {
        if (m_prefCapture.empty()) {
            return;
        }
        m_prefCapture.clear();
        g_stageKeyCapture = false;
        say("key capture cancelled");
        reopenPrefs();
    }

    void AfterflowOverlay::applyPrefKey(Keybind const& keybind, bool clear) {
        auto const settingName = m_prefCapture;
        m_prefCapture.clear();
        g_stageKeyCapture = false;
        if (!settingName.empty()) {
            std::vector<Keybind> bindings;
            if (!clear) {
                bindings.push_back(keybind);
            }
            if (auto setting = geode::cast::typeinfo_pointer_cast<KeybindSettingV3>(Mod::get()->getSetting(settingName))) {
                setting->setValue(bindings);
            }
            (void)Mod::get()->saveData();
            if (clear) {
                say("{} key cleared", settingName);
            }
            else {
                say("{} -> {}", lowercaseText(keybind.toString()), settingName);
            }
        }
        reopenPrefs();
    }

    void AfterflowOverlay::handlePrefsTap(CCPoint const& point) {
        auto const card = prefsCardRect();
        if (!card.containsPoint(point)) {
            m_prefCapture.clear();
            g_stageKeyCapture = false;
            dismissPrefsLayer();
            return;
        }
        for (auto const& hit : m_prefHits) {
            if (!hit.rect.containsPoint(point)) {
                continue;
            }
            playUiSound("afterflow-ui-tap.wav");
            if (hit.action != PrefAction::Key && !m_prefCapture.empty()) {
                m_prefCapture.clear();
                g_stageKeyCapture = false;
            }
            auto const key = hit.key;
            int const arg = hit.arg;
            switch (hit.action) {
                case PrefAction::Close: {
                    dismissPrefsLayer();
                    return;
                }
                case PrefAction::Page: {
                    m_prefsPage = arg;
                    reopenPrefs(2);
                    return;
                }
                case PrefAction::Key: {
                    if (m_prefCapture == key) {
                        cancelPrefCapture();
                    }
                    else {
                        beginPrefCapture(key);
                    }
                    return;
                }
                case PrefAction::Style: {
                    auto* mod = Mod::get();
                    if (arg == 0) {
                        mod->setSettingValue<bool>("potato-mode", false);
                        mod->setSettingValue<bool>("ui-glass", false);
                    }
                    else if (arg == 1) {
                        mod->setSettingValue<bool>("potato-mode", false);
                        mod->setSettingValue<bool>("ui-glass", true);
                        glass::captureBackdrop(this);
                    }
                    else {
                        mod->setSettingValue<bool>("potato-mode", true);
                    }
                    say("style: {}", potatoMode() ? "potato" : (getUIGlass() ? "glass" : "classic"));
                    reopenPrefs();
                    return;
                }
                case PrefAction::Toggle: {
                    if (key == "safe-mode") {
                        bool const next = !safeModeOn();
                        setSafeMode(next);
                        if (m_safeModeLabel) {
                            locSet(m_safeModeLabel, safeModeText());
                            m_safeModeLabel->setScale(SETTINGS_BUTTON_SCALE * 1.45f);
                            fitLabelToWidth(m_safeModeLabel, SAFE_MODE_WIDTH - 16.f);
                        }
                        styleSafeModeButton(m_safeModeButton, m_safeModeLabel, next);
                        say("safe mode {}", next ? "on" : "off");
                    }
                    else {
                        bool const next = !Mod::get()->getSettingValue<bool>(key);
                        Mod::get()->setSettingValue<bool>(key, next);
                    }
                    reopenPrefs();
                    return;
                }
                case PrefAction::Step: {
                    bool const isPanel = key == "ui-panel-scale";
                    double const low = isPanel ? PANEL_SCALE_MIN : FONT_SCALE_MIN;
                    double const high = isPanel ? PANEL_SCALE_MAX : FONT_SCALE_MAX;
                    double value = Mod::get()->getSettingValue<double>(key) + (arg > 0 ? 0.05 : -0.05);
                    value = std::round(std::clamp(value, low, high) * 100.0) / 100.0;
                    Mod::get()->setSettingValue<double>(key, value);
                    reopenPrefs();
                    return;
                }
                case PrefAction::Theme: {
                    applyTheme(arg);
                    reopenPrefs();
                    return;
                }
            }
            return;
        }
    }

    void AfterflowOverlay::buildPrefsLayer(int animation) {
        if (!m_deck || m_prefsLayer) {
            return;
        }
        auto const card = prefsCardRect();
        float const width = card.size.width;
        float const height = card.size.height;
        m_prefHits.clear();
        m_prefsPage = std::clamp(m_prefsPage, 0, PREFS_PAGE_COUNT - 1);

        m_prefsLayer = CCNode::create();
        m_prefsLayer->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
        m_deck->addChild(m_prefsLayer, 41);

        if (auto* shade = makeDrawNode()) {
            shade->drawRect(
                CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT),
                color4(4, 5, 8, getUIGlass() ? 120 : 196),
                0.f,
                color4(0, 0, 0, 0)
            );
            m_prefsLayer->addChild(shade, 0);
        }

        auto* sheet = CCNode::create();
        placeSheet(sheet, card);
        m_prefsLayer->addChild(sheet, 1);
        if (animation == 1) {
            sheetOpenAnimation(sheet, card);
        }
        else if (animation == 2) {
            sheetPopAnimation(sheet, card, 0.97f);
        }

        if (auto* glow = makeDrawNode()) {
            drawCurvedRect(
                glow,
                CCRect(-5.f, -5.f, width + 10.f, height + 10.f),
                18.f,
                color4(accentColor(), 18),
                color4(0, 0, 0, 0),
                0.f
            );
            sheet->addChild(glow, 0);
        }

        if (auto* back = makeDrawNode()) {
            drawCurvedRect(
                back,
                CCRect(0.f, 0.f, width, height),
                14.f,
                color4(getUISurfaceColor(), getUIGlass() ? (lightSurface() ? 228 : 210) : 252),
                color4(accentColor(), 96),
                1.f
            );
            back->drawSegment(
                CCPoint(20.f, height - 104.f),
                CCPoint(width - 20.f, height - 104.f),
                1.f,
                panelTint(24)
            );
            sheet->addChild(back, 1);
        }

        if (auto* title = makeLabel("preferences", true, 0.88f, accentColor())) {
            title->setAnchorPoint(CCPoint(0.f, 0.5f));
            title->setPosition(CCPoint(22.f, height - 40.f));
            sheet->addChild(title, 2);
        }

        auto const toDeck = [&card](CCRect const& local) {
            return CCRect(card.origin.x + local.origin.x, card.origin.y + local.origin.y, local.size.width, local.size.height);
        };
        auto const addHit = [this, &toDeck](CCRect const& local, PrefAction action, std::string const& key, int arg) {
            m_prefHits.push_back(PrefHit{ toDeck(local), action, key, arg });
        };

        {
            CCRect const closeRect(width - 50.f, height - 56.f, 30.f, 30.f);
            auto* closeBack = makeDrawNode();
            drawCurvedRect(closeBack, CCRect(0.f, 0.f, closeRect.size.width, closeRect.size.height), 6.f, panelTint(10), panelTint(34), 1.f);
            closeBack->setPosition(closeRect.origin);
            sheet->addChild(closeBack, 2);
            if (auto* x = makeLabel("x", false, 0.58f, softTextColor())) {
                x->setPosition(CCPoint(closeRect.size.width * 0.5f, closeRect.size.height * 0.5f));
                closeBack->addChild(x);
            }
            addHit(closeRect, PrefAction::Close, "", 0);
        }

        char const* const pageNames[PREFS_PAGE_COUNT] = { "look", "colors", "keys", "stages", "system" };
        for (int index = 0; index < PREFS_PAGE_COUNT; ++index) {
            CCRect const rect(22.f + static_cast<float>(index) * 112.f, height - 94.f, 104.f, 32.f);
            makeToggleButton(sheet, rect, pageNames[index], nullptr, index == m_prefsPage);
            addHit(rect, PrefAction::Page, "", index);
        }

        float const top = height - 116.f;
        float const colWidth = (width - 54.f) * 0.5f;
        auto const colX = [colWidth](int column) {
            return 22.f + static_cast<float>(column) * (colWidth + 10.f);
        };

        auto const addRow = [sheet](CCRect const& local, std::string const& name, std::string const& value, bool on, float valueInset) {
            auto* rowBack = makeDrawNode();
            if (!rowBack) {
                return;
            }
            rowBack->setPosition(local.origin);
            if (on) {
                drawCurvedRect(rowBack, CCRect(0.f, 0.f, local.size.width, local.size.height), 9.f, color4(accentColor(), 40), color4(accentColor(), 170), 1.f);
            }
            else {
                drawCurvedRect(rowBack, CCRect(0.f, 0.f, local.size.width, local.size.height), 9.f, panelTint(8), panelTint(24), 1.f);
            }
            sheet->addChild(rowBack, 2);
            if (auto* nameLabel = makeLabel(name, false, 0.46f, onSurfaceStrong())) {
                nameLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
                nameLabel->setPosition(CCPoint(14.f, local.size.height * 0.5f));
                fitLabelToWidth(nameLabel, local.size.width * 0.58f - 14.f);
                rowBack->addChild(nameLabel);
            }
            if (auto* valueLabel = makeLabel(value, false, 0.46f, on ? accentColor() : softTextColor())) {
                valueLabel->setAnchorPoint(CCPoint(1.f, 0.5f));
                valueLabel->setPosition(CCPoint(local.size.width - 14.f - valueInset, local.size.height * 0.5f));
                fitLabelToWidth(valueLabel, local.size.width * 0.4f - valueInset);
                rowBack->addChild(valueLabel);
            }
        };

        auto const addHint = [sheet](std::string const& text, float y) {
            if (auto* hint = makeLabel(text, false, 0.38f, faintTextColor())) {
                hint->setAnchorPoint(CCPoint(0.f, 0.5f));
                hint->setPosition(CCPoint(22.f, y));
                sheet->addChild(hint, 2);
            }
        };

        auto const onOff = [](bool on) -> std::string {
            return on ? "on" : "off";
        };

        if (m_prefsPage == 0) {
            if (auto* label = makeLabel("style", false, 0.42f, faintTextColor())) {
                label->setAnchorPoint(CCPoint(0.f, 0.5f));
                label->setPosition(CCPoint(22.f, top - 6.f));
                sheet->addChild(label, 2);
            }
            int const styleNow = potatoMode() ? 2 : (getUIGlass() ? 1 : 0);
            char const* const styleNames[3] = { "classic", "glass", "potato" };
            float const segWidth = (width - 44.f - 20.f) / 3.f;
            for (int index = 0; index < 3; ++index) {
                CCRect const rect(22.f + static_cast<float>(index) * (segWidth + 10.f), top - 62.f, segWidth, 44.f);
                makeToggleButton(sheet, rect, styleNames[index], nullptr, index == styleNow);
                addHit(rect, PrefAction::Style, "", index);
            }

            CCRect const glowRect(colX(0), top - 116.f, colWidth, 44.f);
            addRow(glowRect, "glow", onOff(getUIGlow()), getUIGlow(), 0.f);
            addHit(glowRect, PrefAction::Toggle, "ui-glow", 0);

            bool const soundsOn = Mod::get()->getSettingValue<bool>("ui-sounds");
            CCRect const soundsRect(colX(1), top - 116.f, colWidth, 44.f);
            addRow(soundsRect, "interface sounds", onOff(soundsOn), soundsOn, 0.f);
            addHit(soundsRect, PrefAction::Toggle, "ui-sounds", 0);

            char const* const scaleKeys[2] = { "ui-panel-scale", "ui-font-scale" };
            char const* const scaleNames[2] = { "panel scale", "font scale" };
            for (int index = 0; index < 2; ++index) {
                CCRect const rect(colX(index), top - 170.f, colWidth, 44.f);
                double const value = Mod::get()->getSettingValue<double>(scaleKeys[index]);
                float const inset = 26.f * 2.f + 8.f + 10.f;
                addRow(rect, scaleNames[index], fmt::format("{}%", static_cast<int>(std::lround(value * 100.0))), false, inset);
                CCRect const minusRect(rect.getMaxX() - 14.f - 26.f * 2.f - 8.f, rect.getMidY() - 13.f, 26.f, 26.f);
                CCRect const plusRect(rect.getMaxX() - 14.f - 26.f, rect.getMidY() - 13.f, 26.f, 26.f);
                makeDeckButton(sheet, minusRect, "-", false, false, 0.6f, true);
                makeDeckButton(sheet, plusRect, "+", false, false, 0.6f, true);
                addHit(minusRect, PrefAction::Step, scaleKeys[index], -1);
                addHit(plusRect, PrefAction::Step, scaleKeys[index], 1);
            }
        }
        else if (m_prefsPage == 1) {
            float const pitch = (width - 44.f) / 12.f;
            auto const current = getUIPrimaryColor();
            auto* swatches = makeDrawNode();
            if (swatches) {
                sheet->addChild(swatches, 2);
            }
            for (int index = 0; index < THEME_COUNT; ++index) {
                int const column = index % 12;
                int const row = index / 12;
                CCPoint const center(22.f + pitch * (static_cast<float>(column) + 0.5f), top - 40.f - static_cast<float>(row) * 62.f);
                auto const color = hexColor(THEMES[index].primary);
                bool const selected = color.r == current.r && color.g == current.g && color.b == current.b;
                if (swatches) {
                    swatches->drawCircle(
                        center,
                        15.f,
                        color4(color, 255),
                        selected ? 2.5f : 1.f,
                        selected ? color4(onSurfaceStrong(), 255) : panelTint(60),
                        32
                    );
                }
                addHit(CCRect(center.x - pitch * 0.5f, center.y - 28.f, pitch, 56.f), PrefAction::Theme, "", index);
            }
            addHint("tap a color to apply it", 40.f);
        }
        else if (m_prefsPage == 2) {
            struct KeyRow {
                char const* setting;
                char const* name;
            };
            KeyRow const rows[8] = {
                { KEYBIND_TERMINAL, "panel" },
                { KEYBIND_STAGE, "cycle stages" },
                { KEYBIND_STAGE_PREV, "previous stage" },
                { KEYBIND_SPAM, "spam assist" },
                { KEYBIND_CLICK_P1, "player 1 click" },
                { KEYBIND_CLICK_P2, "player 2 click" },
                { KEYBIND_CLICK_SOUND, "click sound" },
                { KEYBIND_PERF_PROTECTION, "performance protection" },
            };
            for (int index = 0; index < 8; ++index) {
                CCRect const rect(colX(index % 2), top - 44.f - static_cast<float>(index / 2) * 54.f, colWidth, 44.f);
                bool const capturing = m_prefCapture == rows[index].setting;
                addRow(rect, rows[index].name, capturing ? std::string("press a key...") : lowercaseText(keybindList(rows[index].setting)), capturing, 0.f);
                addHit(rect, PrefAction::Key, rows[index].setting, 0);
            }
            addHint("tap a row, then press a key. esc cancels, backspace clears", 24.f);
        }
        else if (m_prefsPage == 3) {
            int placed = 0;
            for (int index = 0; index < STAGE_TABLE_SIZE + CUSTOM_STAGE_LIMIT; ++index) {
                auto const setting = stageKeySetting(index);
                if (setting.empty()) {
                    continue;
                }
                CCRect const rect(colX(placed % 2), top - 30.f - static_cast<float>(placed / 2) * 34.f, colWidth, 30.f);
                bool const capturing = m_prefCapture == setting;
                addRow(rect, stageTitleAt(index), capturing ? std::string("press a key...") : lowercaseText(keybindList(setting)), capturing, 0.f);
                addHit(rect, PrefAction::Key, setting, 0);
                ++placed;
            }
            addHint("tap a row, then press a key. esc cancels, backspace clears", 14.f);
        }
        else {
            struct ToggleRow {
                char const* name;
                char const* key;
            };
            std::vector<ToggleRow> rows = {
                { "performance protection", "perf-protection" },
                { "safe mode", "safe-mode" },
                { "terminal", "terminal-enabled" },
                { "check for updates", "update-check" },
                { "spam assist", "spam-enabled" },
                { "click sound", "click-sound-enabled" },
                { "release sound", "click-sound-release" },
            };
            if (isMobileHost()) {
                rows.push_back({ "floating button", "mobile-floating-button" });
            }
            for (size_t index = 0; index < rows.size(); ++index) {
                CCRect const rect(colX(static_cast<int>(index % 2)), top - 44.f - static_cast<float>(index / 2) * 54.f, colWidth, 44.f);
                bool const on = std::string(rows[index].key) == "safe-mode" ? safeModeOn() : Mod::get()->getSettingValue<bool>(rows[index].key);
                addRow(rect, rows[index].name, onOff(on), on, 0.f);
                addHit(rect, PrefAction::Toggle, rows[index].key, 0);
            }
        }
    }

    char const* const SOUND_NAMES[2][SOUND_VARIANTS] = {
        {
            "mouse", "gaming", "old mouse", "blue", "red", "brown", "membrane", "laptop", "thock", "topre",
            "silver", "cream", "tactile", "typewriter", "low", "trackpad", "button", "dome", "bar", "optical",
        },
        {
            "deep mouse", "heavy mouse", "soft key", "clicky", "muted", "felt", "foam", "gasket", "poron", "lubed",
            "heavy blue", "heavy red", "heavy brown", "low thock", "deep thock", "thud", "knock", "tap", "wood tap", "desk",
        },
    };

    void AfterflowOverlay::buildSoundLayer(bool animate) {
        if (!m_deck || m_soundLayer) {
            return;
        }
        auto const card = soundCardRect();
        float const width = card.size.width;
        float const height = card.size.height;

        m_soundSet = clickSoundChoice() > SOUND_VARIANTS ? 1 : 0;
        m_soundLayer = CCNode::create();
        m_soundLayer->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
        m_deck->addChild(m_soundLayer, 40);

        if (auto* shade = makeDrawNode()) {
            shade->drawRect(
                CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT),
                color4(4, 5, 8, getUIGlass() ? 120 : 196),
                0.f,
                color4(0, 0, 0, 0)
            );
            m_soundLayer->addChild(shade, 0);
        }

        auto* sheet = CCNode::create();
        placeSheet(sheet, card);
        m_soundLayer->addChild(sheet, 1);
        if (animate) {
            sheetOpenAnimation(sheet, card);
        }

        if (auto* glow = makeDrawNode()) {
            drawCurvedRect(
                glow,
                CCRect(-5.f, -5.f, width + 10.f, height + 10.f),
                18.f,
                color4(accentColor(), 18),
                color4(0, 0, 0, 0),
                0.f
            );
            sheet->addChild(glow, 0);
        }

        if (auto* back = makeDrawNode()) {
            drawCurvedRect(
                back,
                CCRect(0.f, 0.f, width, height),
                14.f,
                color4(getUISurfaceColor(), getUIGlass() ? (lightSurface() ? 228 : 210) : 252),
                color4(accentColor(), 96),
                1.f
            );
            back->drawSegment(
                CCPoint(20.f, height - 92.f),
                CCPoint(width - 20.f, height - 92.f),
                1.f,
                panelTint(24)
            );
            sheet->addChild(back, 1);
        }

        if (auto* title = makeLabel("custom click sounds", true, 0.88f, accentColor())) {
            title->setAnchorPoint(CCPoint(0.f, 0.5f));
            title->setPosition(CCPoint(22.f, height - 38.f));
            fitLabelToWidth(title, width - 90.f);
            sheet->addChild(title, 2);
        }
        if (auto* subtitle = makeLabel("40 clicks for every device, press and release, volume up to 200%", false, 0.44f, faintTextColor())) {
            subtitle->setAnchorPoint(CCPoint(0.f, 0.5f));
            subtitle->setPosition(CCPoint(22.f, height - 64.f));
            fitLabelToWidth(subtitle, width - 44.f);
            sheet->addChild(subtitle, 2);
        }

        auto const addButton = [sheet, &card](CCRect const& rect, char const* text, float scale) {
            auto* back = makeDrawNode();
            if (!back) {
                return;
            }
            drawCurvedRect(back, CCRect(0.f, 0.f, rect.size.width, rect.size.height), 6.f, panelTint(10), panelTint(34), 1.f);
            back->setPosition(CCPoint(rect.getMinX() - card.getMinX(), rect.getMinY() - card.getMinY()));
            sheet->addChild(back, 2);
            if (auto* label = makeLabel(text, false, scale, softTextColor())) {
                label->setPosition(CCPoint(rect.size.width * 0.5f, rect.size.height * 0.5f));
                fitLabelToWidth(label, rect.size.width - 6.f);
                back->addChild(label);
            }
        };
        addButton(soundCloseRect(), "x", 0.58f);
        addButton(soundMinusRect(), "-", 0.7f);
        addButton(soundPlusRect(), "+", 0.7f);

        if (auto* volumeLabel = makeLabel("volume", false, 0.5f, softTextColor())) {
            volumeLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            volumeLabel->setPosition(CCPoint(22.f, height - 124.f));
            fitLabelToWidth(volumeLabel, 66.f);
            sheet->addChild(volumeLabel, 2);
        }

        if (auto* footer = makeLabel("tap a sound to hear it and pick it", false, 0.4f, faintTextColor())) {
            footer->setAnchorPoint(CCPoint(1.f, 0.5f));
            footer->setPosition(CCPoint(width - 22.f, 24.f));
            fitLabelToWidth(footer, width - 220.f);
            sheet->addChild(footer, 2);
        }

        m_soundBarNode = CCNode::create();
        sheet->addChild(m_soundBarNode, 3);
        m_soundCellsNode = CCNode::create();
        sheet->addChild(m_soundCellsNode, 3);
        drawSoundVolume();
        drawSoundCells();
    }

    void AfterflowOverlay::closeSoundLayer() {
        m_soundDragging = false;
        m_soundBarNode = nullptr;
        m_soundCellsNode = nullptr;
        if (m_soundLayer) {
            m_soundLayer->removeFromParentAndCleanup(true);
            m_soundLayer = nullptr;
        }
    }

    void AfterflowOverlay::dismissSoundLayer() {
        m_soundDragging = false;
        m_soundBarNode = nullptr;
        m_soundCellsNode = nullptr;
        auto* layer = m_soundLayer;
        m_soundLayer = nullptr;
        dismissSheetLayer(layer);
    }

    void AfterflowOverlay::drawSoundVolume() {
        if (!m_soundBarNode) {
            return;
        }
        m_soundBarNode->removeAllChildrenWithCleanup(true);
        auto const card = soundCardRect();
        auto const bar = soundBarRect();
        float const x = bar.getMinX() - card.getMinX();
        float const y = bar.getMinY() - card.getMinY();
        float const volume = clickSoundVolume();
        float const fillWidth = bar.size.width * (volume / SOUND_VOLUME_MAX);
        ccColor3B const tip = soundVolumeColor(volume);

        if (auto* draw = makeDrawNode()) {
            drawCurvedRect(draw, CCRect(x, y, bar.size.width, bar.size.height), 4.f, panelTint(14), panelTint(34), 1.f);
            float const slice = bar.size.width / static_cast<float>(SOUND_BAR_SLICES);
            for (int index = 0; index < SOUND_BAR_SLICES; ++index) {
                float const left = slice * static_cast<float>(index);
                if (left >= fillWidth) {
                    break;
                }
                float const right = std::min(slice * static_cast<float>(index + 1), fillWidth);
                float const sample = (left + right) * 0.5f / bar.size.width * SOUND_VOLUME_MAX;
                draw->drawRect(
                    CCRect(x + left, y + 1.f, right - left, bar.size.height - 2.f),
                    color4(soundVolumeColor(sample), soundVolumeAlpha(sample)),
                    0.f,
                    color4(0, 0, 0, 0)
                );
            }
            float const markX = x + bar.size.width * 0.5f;
            draw->drawSegment(CCPoint(markX, y - 4.f), CCPoint(markX, y + bar.size.height + 4.f), 0.75f, panelTint(70));
            draw->drawCircle(
                CCPoint(x + fillWidth, y + bar.size.height * 0.5f),
                8.f,
                color4(tip, 255),
                1.5f,
                color4(onSurfaceStrong(), 230),
                24
            );
            m_soundBarNode->addChild(draw, 0);
        }

        int const percent = static_cast<int>(std::lround(volume * 100.f));
        if (auto* value = makeLabel(std::to_string(percent) + "%", false, 0.62f, tip)) {
            auto const center = soundValueCenter();
            value->setPosition(CCPoint(center.x - card.getMinX(), center.y - card.getMinY()));
            fitLabelToWidth(value, 58.f);
            m_soundBarNode->addChild(value, 1);
        }
    }

    void AfterflowOverlay::drawSoundCells() {
        if (!m_soundCellsNode) {
            return;
        }
        m_soundCellsNode->removeAllChildrenWithCleanup(true);
        auto const card = soundCardRect();
        {
            auto const rect = soundReleaseRect();
            bool const on = clickReleaseOn();
            if (auto* back = makeDrawNode()) {
                CCRect const local(0.f, 0.f, rect.size.width, rect.size.height);
                if (on) {
                    drawCurvedRect(back, local, 7.f, color4(accentColor(), 58), color4(accentColor(), 210), 1.f);
                }
                else {
                    drawCurvedRect(back, local, 7.f, panelTint(8), panelTint(24), 1.f);
                }
                back->setPosition(CCPoint(rect.getMinX() - card.getMinX(), rect.getMinY() - card.getMinY()));
                m_soundCellsNode->addChild(back, 0);
                if (auto* label = makeLabel(on ? "release sound on" : "release sound off", false, 0.4f, on ? accentColor() : softTextColor())) {
                    label->setPosition(CCPoint(
                        rect.getMinX() - card.getMinX() + rect.size.width * 0.5f,
                        rect.getMinY() - card.getMinY() + rect.size.height * 0.5f
                    ));
                    fitLabelToWidth(label, rect.size.width - 10.f);
                    m_soundCellsNode->addChild(label, 1);
                }
            }
        }
        for (int set = 0; set < 2; ++set) {
            auto const rect = soundTabRect(set);
            bool const active = m_soundSet == set;
            if (auto* back = makeDrawNode()) {
                CCRect const local(0.f, 0.f, rect.size.width - 4.f, rect.size.height);
                if (active) {
                    drawCurvedRect(back, local, 12.f, color4(accentColor(), 70), color4(accentColor(), 220), 1.f);
                }
                else {
                    drawCurvedRect(back, local, 12.f, panelTint(8), panelTint(26), 1.f);
                }
                back->setPosition(CCPoint(rect.getMinX() - card.getMinX() + 2.f, rect.getMinY() - card.getMinY()));
                m_soundCellsNode->addChild(back, 0);
            }
            std::string const text = set == 1 ? "mobile - 20 sounds" : "pc - 20 sounds";
            if (auto* label = makeLabel(text, false, 0.46f, active ? accentColor() : softTextColor())) {
                label->setPosition(CCPoint(
                    rect.getMinX() - card.getMinX() + rect.size.width * 0.5f,
                    rect.getMinY() - card.getMinY() + rect.size.height * 0.5f
                ));
                fitLabelToWidth(label, rect.size.width - 22.f);
                m_soundCellsNode->addChild(label, 1);
            }
        }
        bool const touchSet = m_soundSet == 1;
        int const chosen = clickSoundChoice() - (touchSet ? SOUND_VARIANTS : 0);
        for (int index = 0; index < SOUND_VARIANTS; ++index) {
            auto const rect = soundCellRect(index);
            bool const selected = chosen == index + 1;
            auto* back = makeDrawNode();
            if (!back) {
                continue;
            }
            CCRect const local(0.f, 0.f, rect.size.width, rect.size.height);
            if (selected) {
                drawCurvedRect(back, local, 10.f, color4(accentColor(), 70), color4(accentColor(), 230), 1.f);
            }
            else {
                drawCurvedRect(back, local, 10.f, panelTint(8), panelTint(24), 1.f);
            }
            back->setPosition(CCPoint(rect.getMinX() - card.getMinX(), rect.getMinY() - card.getMinY()));
            m_soundCellsNode->addChild(back, 0);
            if (auto* label = makeLabel(SOUND_NAMES[m_soundSet][index], false, 0.42f, selected ? accentColor() : softTextColor())) {
                label->setPosition(CCPoint(
                    rect.getMinX() - card.getMinX() + rect.size.width * 0.5f,
                    rect.getMinY() - card.getMinY() + rect.size.height * 0.5f
                ));
                fitLabelToWidth(label, rect.size.width - 10.f);
                m_soundCellsNode->addChild(label, 1);
            }
        }
    }

    void AfterflowOverlay::setSoundVolume(float volume) {
        long const steps = std::clamp(
            std::lround(volume / SOUND_VOLUME_STEP),
            0L,
            std::lround(SOUND_VOLUME_MAX / SOUND_VOLUME_STEP)
        );
        double const value = static_cast<double>(steps * 5) / 100.0;
        if (std::abs(value - static_cast<double>(clickSoundVolume())) < 0.001) {
            return;
        }
        Mod::get()->setSettingValue<double>("click-sound-volume", value);
        drawSoundVolume();
    }

    void AfterflowOverlay::setSoundVolumeFromX(float x) {
        auto const bar = soundBarRect();
        float const ratio = std::clamp((x - bar.getMinX()) / bar.size.width, 0.f, 1.f);
        setSoundVolume(ratio * SOUND_VOLUME_MAX);
    }

    void AfterflowOverlay::pickSound(bool touchSet, int variant) {
        Mod::get()->setSettingValue<int64_t>("click-sound", static_cast<int64_t>(variant + (touchSet ? SOUND_VARIANTS : 0)));
        drawSoundCells();
        if (m_soundLayer) {
            sheetPopAnimation(m_soundLayer->getChildByTag(SHEET_TAG), soundCardRect(), 0.985f);
        }
        playSoundVariant(touchSet, variant, clickSoundVolume());
        if (clickReleaseOn()) {
            Loader::get()->queueInMainThread([touchSet, variant] {
                playSoundVariant(touchSet, variant, clickSoundVolume(), true);
            });
        }
    }

    void AfterflowOverlay::handleSoundTap(CCPoint const& point) {
        if (soundCloseRect().containsPoint(point) || !soundCardRect().containsPoint(point)) {
            dismissSoundLayer();
            return;
        }
        if (soundMinusRect().containsPoint(point) || soundPlusRect().containsPoint(point)) {
            float const direction = soundPlusRect().containsPoint(point) ? 1.f : -1.f;
            setSoundVolume(clickSoundVolume() + direction * SOUND_VOLUME_STEP);
            playChosenSound(clickSoundVolume());
            return;
        }
        if (soundReleaseRect().containsPoint(point)) {
            bool const next = !clickReleaseOn();
            Mod::get()->setSettingValue<bool>("click-sound-release", next);
            drawSoundCells();
            if (next) {
                playChosenSound(clickSoundVolume(), true);
            }
            return;
        }
        for (int set = 0; set < 2; ++set) {
            if (soundTabRect(set).containsPoint(point)) {
                if (m_soundSet != set) {
                    m_soundSet = set;
                    drawSoundCells();
                    if (m_soundLayer) {
                        sheetPopAnimation(m_soundLayer->getChildByTag(SHEET_TAG), soundCardRect(), 0.97f);
                    }
                }
                return;
            }
        }
        for (int index = 0; index < SOUND_VARIANTS; ++index) {
            if (soundCellRect(index).containsPoint(point)) {
                pickSound(m_soundSet == 1, index + 1);
                return;
            }
        }
    }

    void AfterflowOverlay::buildLogLayer() {
        if (!m_deck || m_logLayer) {
            return;
        }
        auto const card = logViewCardRect();
        float const width = card.size.width;
        float const height = card.size.height;

        m_logViewScroll = 0.f;
        m_logLayer = CCNode::create();
        m_logLayer->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
        m_deck->addChild(m_logLayer, 40);

        if (auto* shade = makeDrawNode()) {
            shade->drawRect(
                CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT),
                color4(4, 5, 8, 196),
                0.f,
                color4(0, 0, 0, 0)
            );
            m_logLayer->addChild(shade, 0);
        }

        auto* sheet = CCNode::create();
        sheet->setPosition(card.origin);
        m_logLayer->addChild(sheet, 1);

        if (auto* glow = makeDrawNode()) {
            drawCurvedRect(
                glow,
                CCRect(-5.f, -5.f, width + 10.f, height + 10.f),
                18.f,
                color4(accentColor(), 18),
                color4(0, 0, 0, 0),
                0.f
            );
            sheet->addChild(glow, 0);
        }

        if (auto* back = makeDrawNode()) {
            drawCurvedRect(
                back,
                CCRect(0.f, 0.f, width, height),
                14.f,
                color4(getUISurfaceColor(), 252),
                color4(accentColor(), 96),
                1.f
            );
            back->drawSegment(
                CCPoint(20.f, height - 56.f),
                CCPoint(width - 20.f, height - 56.f),
                1.f,
                panelTint(24)
            );
            sheet->addChild(back, 1);
        }

        m_logViewTitleLabel = makeLabel("activity log", true, 0.82f, accentColor());
        if (m_logViewTitleLabel) {
            m_logViewTitleLabel->setAnchorPoint(CCPoint(0.f, 0.5f));
            m_logViewTitleLabel->setPosition(CCPoint(24.f, height - 32.f));
            sheet->addChild(m_logViewTitleLabel, 2);
        }

        m_logViewCountLabel = makeLabel("0 events", false, 0.52f, faintTextColor());
        if (m_logViewCountLabel) {
            m_logViewCountLabel->setAnchorPoint(CCPoint(1.f, 0.5f));
            m_logViewCountLabel->setPosition(CCPoint(width - 60.f, height - 32.f));
            fitLabelToWidth(m_logViewCountLabel, 220.f);
            sheet->addChild(m_logViewCountLabel, 2);
        }

        {
            auto close = logViewCloseRect();
            CCPoint local(close.getMinX() - card.getMinX(), close.getMinY() - card.getMinY());
            auto* closeBack = makeDrawNode();
            drawCurvedRect(closeBack, CCRect(0.f, 0.f, close.size.width, close.size.height), 6.f,
                panelTint(10), panelTint(34), 1.f);
            closeBack->setPosition(local);
            sheet->addChild(closeBack, 2);
            if (auto* x = makeLabel("x", false, 0.58f, softTextColor())) {
                x->setPosition(CCPoint(close.size.width * 0.5f, close.size.height * 0.5f));
                closeBack->addChild(x);
            }
        }

        for (int row = 0; row < LOG_VIEW_LINE_COUNT; ++row) {
            auto* line = makeLabel("", false, LOG_VIEW_LINE_SCALE, logTextColor());
            if (!line) {
                continue;
            }
            line->setAnchorPoint(CCPoint(0.f, 0.5f));
            line->setPosition(CCPoint(26.f, height - 74.f - static_cast<float>(row) * LOG_VIEW_LINE_STEP));
            sheet->addChild(line, 3);
            m_logViewLines[row] = line;
        }

        if (auto* hint = makeLabel("drag or scroll to move - tap the list to jump back to latest", false, 0.4f, faintTextColor())) {
            hint->setAnchorPoint(CCPoint(0.5f, 0.5f));
            hint->setPosition(CCPoint(width * 0.5f, 12.f));
            fitLabelToWidth(hint, width - 40.f);
            sheet->addChild(hint, 3);
        }

        m_logViewBar = makeDrawNode();
        sheet->addChild(m_logViewBar, 2);

        refresh();
    }

    void AfterflowOverlay::closeLogLayer() {
        m_logViewDragging = false;
        m_logViewDragMoved = false;
        if (m_logLayer) {
            m_logLayer->removeFromParentAndCleanup(true);
            m_logLayer = nullptr;
        }
        for (int row = 0; row < LOG_VIEW_LINE_COUNT; ++row) {
            m_logViewLines[row] = nullptr;
        }
        m_logViewTitleLabel = nullptr;
        m_logViewCountLabel = nullptr;
        m_logViewBar = nullptr;
    }

    void AfterflowOverlay::applyChip() {
        if (!m_chipBar) {
            return;
        }
        glass::clear(m_chipBar);
        bool values[CHIP_COUNT] = { state.consoleEnabled, state.waveMarginEnabled, state.showPathEnabled };
        for (int index = 0; index < CHIP_COUNT; ++index) {
            auto cell = chipRect(index);
            float dotX = cell.getMinX() + 12.f;
            float dotY = cell.getMidY();
            bool isOn = values[index];
            float radius = 5.f;
            if (isOn) {
                drawCurvedRect(m_chipBar, cell, radius, color4(accentColor(), 34), color4(accentColor(), 120), 1.f);
                m_chipBar->drawCircle(CCPoint(dotX, dotY), 4.f, color4(accentColor(), 255), 0.f, color4(0, 0, 0, 0), 18);
            }
            else {
                drawCurvedRect(m_chipBar, cell, radius, panelTint(8), panelTint(26), 1.f);
                m_chipBar->drawCircle(CCPoint(dotX, dotY), 3.f, panelTint(70), 0.f, color4(0, 0, 0, 0), 18);
            }
            if (m_chipLabels[index]) {
                m_chipLabels[index]->setColor(isOn ? logTextColor() : softTextColor());
                m_chipLabels[index]->setOpacity(isOn ? 255 : 190);
            }
        }
    }

    void AfterflowOverlay::applyTab() {
        if (m_activeTab < 0) { m_activeTab = 0; }
        if (m_activeTab >= TAB_COUNT) { m_activeTab = TAB_COUNT - 1; }

        if (m_tabBar) {
            auto slot = tabSlotRect(tabSlotOfId(m_activeTab));
            m_tabIndTarget = slot.origin.y;
            if (m_tabIndY < 0.f || !m_isOpen) {
                m_tabIndY = m_tabIndTarget;
            }
            drawTabIndicator();
        }

        layoutTabLabels();
        if (auto* active = m_tabLabels[tabSlotOfId(m_activeTab)]) {
            if (m_lastAppliedTab >= 0 && m_lastAppliedTab != m_activeTab && m_isOpen) {
                active->setOpacity(110);
                active->runAction(CCFadeTo::create(0.22f, 255));
            }
        }
        m_lastAppliedTab = m_activeTab;
        if (m_pageTitleLabel) {
            locSet(m_pageTitleLabel, tabName(m_activeTab));
            m_pageTitleLabel->setScale(PAGE_TITLE_SCALE * getUIFontScale());
            fitLabelToWidth(m_pageTitleLabel, TAB_IND_WIDTH);
        }
        if (m_modeTicksPane) { m_modeTicksPane->setVisible(m_activeTab == 3); }
        if (m_spamPane) { m_spamPane->setVisible(m_activeTab == 4); }
        if (m_activeTab == 4) { refreshSpam(); }
        if (m_fpsPane) { m_fpsPane->setVisible(m_activeTab == 5); }
        if (m_activeTab == 5) { refreshFps(); }

        if (m_modeTicksBar) { m_modeTicksBar->setVisible(true); }
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            if (m_modeTickNameLabels[index]) { m_modeTickNameLabels[index]->setVisible(true); }
            if (m_modeTickValueLabels[index]) { m_modeTickValueLabels[index]->setVisible(true); }
            if (m_modeTickIcons[index]) { m_modeTickIcons[index]->setVisible(true); }
        }
        for (int index = 0; index < MODE_TICK_COUNT * 4; ++index) {
            if (m_modeTickBtnLabels[index]) { m_modeTickBtnLabels[index]->setVisible(true); }
        }
        if (m_modeTicksHeaderLabel) {
            locSet(m_modeTicksHeaderLabel, "ticks per mode");
            m_modeTicksHeaderLabel->setVisible(false);
        }
        if (m_modeTicksHintLabel) {
            locSet(m_modeTicksHintLabel, "top row -5 / +5, bottom row - / +, tap the tile for auto");
        }
        bool const showLog = m_activeTab == 0;
        bool const showStage = m_activeTab == 1;
        bool const showSettings = m_activeTab == 2;

        if (m_activityLabel) { m_activityLabel->setVisible(false); }
        if (m_activityCountLabel) {
            m_activityCountLabel->setVisible(showLog);
            if (showLog && m_pageTitleLabel) {
                float const titleWidth = m_pageTitleLabel->getContentSize().width * m_pageTitleLabel->getScale();
                m_activityCountLabel->setPosition(CCPoint(LOG_X + 22.f + titleWidth + 10.f, SETTINGS_HEADER_Y));
            }
        }
        for (int i = 0; i < static_cast<int>(sizeof(m_activityLines) / sizeof(m_activityLines[0])); ++i) {
            if (m_activityLines[i]) { m_activityLines[i]->setVisible(showLog); }
        }
        if (m_logHighlight) { m_logHighlight->setVisible(showLog); }
        if (m_copyButton) { m_copyButton->setVisible(showLog); }
        if (m_logExpandButton) { m_logExpandButton->setVisible(showLog); }
        if (m_safeModeButton) { m_safeModeButton->setVisible(showLog); }

        if (m_stageNameLabel) { m_stageNameLabel->setVisible(showStage); }
        if (m_stageIndexLabel) { m_stageIndexLabel->setVisible(showStage); }
        if (m_stageDescriptionLabel) { m_stageDescriptionLabel->setVisible(showStage); }
        for (int i = 0; i < static_cast<int>(sizeof(m_stageNameLabels) / sizeof(m_stageNameLabels[0])); ++i) {
            if (m_stageNameLabels[i]) { m_stageNameLabels[i]->setVisible(showStage); }
        }
        for (int i = 0; i < static_cast<int>(sizeof(m_stageTimingLabels) / sizeof(m_stageTimingLabels[0])); ++i) {
            if (m_stageTimingLabels[i]) { m_stageTimingLabels[i]->setVisible(showStage); }
        }
        if (m_stageTrack) { m_stageTrack->setVisible(showStage); }
        for (int i = 0; i < 3; ++i) {
            bool customShown = showStage && (i == 2 || customStageFor(state.stageIndex));
            if (m_tickValueLabels[i]) { m_tickValueLabels[i]->setVisible(showStage && !customShown); }
            if (m_tickInputs[i]) { m_tickInputs[i]->setVisible(customShown); }
        }
        for (int i = 0; i < 12; ++i) {
            if (m_tickBtnLabels[i]) { m_tickBtnLabels[i]->setVisible(showStage && (i >= 8 || customStageFor(state.stageIndex))); }
        }
        if (m_orbNameLabel) { m_orbNameLabel->setVisible(showStage); }
        if (m_orbSwitchLabel) { m_orbSwitchLabel->setVisible(showStage); }
        if (m_customAddLabel) { m_customAddLabel->setVisible(showStage); }
        if (m_customRemoveLabel) { m_customRemoveLabel->setVisible(showStage && customStageFor(state.stageIndex)); }
        if (m_stageBackButton) { m_stageBackButton->setVisible(false); }
        if (m_stageForwardButton) { m_stageForwardButton->setVisible(false); }

        if (m_settingsHeaderLabel) { m_settingsHeaderLabel->setVisible(false); }
        if (m_settingsBar) { m_settingsBar->setVisible(showSettings); }
        if (m_themeSwatches) { m_themeSwatches->setVisible(showSettings); }
        if (m_settingsHintLabel) { m_settingsHintLabel->setVisible(showSettings); }
        if (m_themeCaptionLabel) { m_themeCaptionLabel->setVisible(showSettings); }
        if (m_themeValueLabel) { m_themeValueLabel->setVisible(showSettings); }
        if (m_modeIconContainer) { m_modeIconContainer->setVisible(showSettings); }
        if (m_importButton) { m_importButton->setVisible(showSettings); }
        if (m_exportButton) { m_exportButton->setVisible(showSettings); }
        if (m_tutorialButton) { m_tutorialButton->setVisible(showSettings); }
        if (m_diagnosticsButton) { m_diagnosticsButton->setVisible(showSettings); }
        if (m_creditsButton) { m_creditsButton->setVisible(showSettings); }
        if (m_floatToggleButton) { m_floatToggleButton->setVisible(showSettings); }
        if (m_floatLookButton) { m_floatLookButton->setVisible(showSettings); }
        if (m_clickSoundButton) { m_clickSoundButton->setVisible(showSettings); }
        if (m_soundLibraryButton) { m_soundLibraryButton->setVisible(showSettings); }
        if (m_configStatusLabel) { m_configStatusLabel->setVisible(showSettings); }
        for (int i = 0; i < SETTINGS_CELL_COUNT; ++i) {
            if (m_settingsNameLabels[i]) { m_settingsNameLabels[i]->setVisible(showSettings); }
            if (m_settingsValueLabels[i]) { m_settingsValueLabels[i]->setVisible(showSettings); }
        }
        for (int i = 0; i < 4; ++i) {
            if (m_settingsStepLabels[i]) { m_settingsStepLabels[i]->setVisible(showSettings); }
        }
        for (int i = 0; i < THEME_COUNT; ++i) {
            if (m_settingsThemeLabels[i]) { m_settingsThemeLabels[i]->setVisible(showSettings); }
        }

        if (m_terminalButton) { m_terminalButton->setVisible(false); }
    }

    void AfterflowOverlay::refreshSpam() {
        if (!m_spamBar || !m_spamPane || m_activeTab != 4) {
            return;
        }
        auto* mod = Mod::get();
        bool const masterOn = mod->getSettingValue<bool>("spam-enabled");
        bool const chipOn[SPAM_CHIP_COUNT] = {
            masterOn,
            mod->getSettingValue<bool>("spam-quick-start"),
            mod->getSettingValue<bool>("spam-go-straight"),
            mod->getSettingValue<bool>("spam-match-speed"),
        };
        char const* const chipText[SPAM_CHIP_COUNT] = { "spam assist", "quick start", "go straight", "match speed" };
        std::string signature;
        for (int index = 0; index < SPAM_CHIP_COUNT; ++index) { signature += chipOn[index] ? '1' : '0'; }
        for (char const* key : { "spam-trigger-cps", "spam-hold-percent", "spam-wave-angle" }) { signature += fmt::format("|{}", spamIntSetting(key)); }
        signature += "|" + mod->getSettingValue<std::string>("spam-wave-path");
        for (int index = 0; index < SM_COUNT; ++index) {
            auto const mode = static_cast<SpamMode>(index);
            signature += fmt::format("|{}{}", mod->getSettingValue<bool>(spamKey("spam-mode-", mode)) ? 'y' : 'n', spamIntSetting(spamKey("spam-cps-", mode).c_str()));
        }
        bool const redraw = signature != m_spamSignature;
        if (redraw) {
            m_spamSignature = signature;
            glass::clear(m_spamBar);
        }
        for (int index = 0; index < SPAM_CHIP_COUNT; ++index) {
            bool const on = chipOn[index];
            auto tint = (index == 0 && !on) ? warningColor() : accentColor();
            if (redraw) {
                drawCurvedRect(m_spamBar, spamChipRect(index), 8.f,
                    on ? color4(tint, 52) : panelTint(8), on ? color4(tint, 170) : panelTint(26), 1.f);
            }
            spamSetText(m_spamChipLabels[index], fmt::format("{} {}", chipText[index], on ? "on" : "off"), 0.56f, SPAM_COL_W - 14.f);
            if (m_spamChipLabels[index] && redraw) {
                m_spamChipLabels[index]->setColor(on ? onSurfaceStrong() : (index == 0 ? warningColor() : softTextColor()));
            }
        }

        auto const path = mod->getSettingValue<std::string>("spam-wave-path");
        std::string const stepNames[SPAM_STEP_COUNT] = { "trigger cps", "hold per click", "wave angle", "wave path" };
        std::string const stepValues[SPAM_STEP_COUNT] = {
            fmt::format("{} cps", spamIntSetting("spam-trigger-cps")),
            fmt::format("{}%", spamIntSetting("spam-hold-percent")),
            fmt::format("{} deg", spamIntSetting("spam-wave-angle")),
            path,
        };
        for (int index = 0; index < SPAM_STEP_COUNT; ++index) {
            if (redraw) {
                drawCurvedRect(m_spamBar, spamStepCellRect(index), 8.f, panelTint(8), panelTint(26), 1.f);
                for (int which = 0; which < 2; ++which) {
                    drawCurvedRect(m_spamBar, spamStepBtnRect(index, which == 1), 6.f, color4(accentColor(), 34), color4(accentColor(), 130), 1.f);
                }
            }
            spamSetText(m_spamStepNames[index], stepNames[index], 0.48f, SPAM_COL_W - 10.f);
            spamSetText(m_spamStepValues[index], stepValues[index], 0.52f, SPAM_COL_W - 84.f);
        }

        for (int index = 0; index < SM_COUNT; ++index) {
            auto const mode = static_cast<SpamMode>(index);
            bool const on = mod->getSettingValue<bool>(spamKey("spam-mode-", mode));
            if (redraw) {
                drawCurvedRect(m_spamBar, spamTileRect(index), 8.f,
                    on ? color4(accentColor(), 30) : panelTint(7), on ? color4(accentColor(), 120) : panelTint(26), 1.f);
                for (int which = 0; which < 2; ++which) {
                    drawCurvedRect(m_spamBar, spamTileBtnRect(index, which == 1), 6.f, color4(accentColor(), 34), color4(accentColor(), 130), 1.f);
                }
            }
            if (m_spamTileNames[index] && redraw) {
                m_spamTileNames[index]->setColor(on ? onSurfaceStrong() : softTextColor());
            }
            if (m_spamTileStates[index] && redraw) {
                locSet(m_spamTileStates[index], on ? "helping" : "off");
                m_spamTileStates[index]->setColor(on ? accentColor() : faintTextColor());
            }
            spamSetText(m_spamTileValues[index], fmt::format("{} cps", spamIntSetting(spamKey("spam-cps-", mode).c_str())), 0.54f, SPAM_COL_W - 90.f);
        }

        if (m_spamStatusLabel) {
            auto view = spamView();
            std::string text;
            ccColor3B color = faintTextColor();
            if (!masterOn) {
                text = "assist off";
                color = warningColor();
            }
            else if (view.active) {
                text = fmt::format("spamming {:.0f} cps / {}", view.cps, view.mode);
                color = accentColor();
            }
            else if (view.yourCps > 0.5) {
                text = fmt::format("you {:.0f} cps", view.yourCps);
                color = softTextColor();
            }
            else {
                text = "waiting for your spam";
            }
            spamSetText(m_spamStatusLabel, text, 0.58f, 300.f);
            if (m_spamStatusLabel->getColor().r != color.r || m_spamStatusLabel->getColor().g != color.g || m_spamStatusLabel->getColor().b != color.b) {
                m_spamStatusLabel->setColor(color);
            }
        }
    }

    void AfterflowOverlay::refreshFps() {
        if (!m_fpsBar || !m_fpsPane || m_activeTab != 5) {
            return;
        }
        refreshFpsSwitch();
        bool const simplePage = m_fpsPage == 1;
        bool const mainShown = !simplePage;
        if (m_fpsBar->isVisible() != mainShown) { m_fpsBar->setVisible(mainShown); }
        if (m_fpsStatusLabel && m_fpsStatusLabel->isVisible() != true) { m_fpsStatusLabel->setVisible(true); }
        if (m_fpsDescLabel) { m_fpsDescLabel->setVisible(mainShown); }
        if (m_fpsTipLabel) { m_fpsTipLabel->setVisible(mainShown); }
        if (m_fpsResName) { m_fpsResName->setVisible(mainShown); }
        if (m_fpsResValue) { m_fpsResValue->setVisible(mainShown); }
        for (int index = 0; index < 2; ++index) { if (m_fpsResGlyphs[index]) { m_fpsResGlyphs[index]->setVisible(mainShown); } }
        for (int index = 0; index < FPS_CHIP_COUNT; ++index) { if (m_fpsChipLabels[index]) { m_fpsChipLabels[index]->setVisible(mainShown); } }
        for (int index = 0; index < FPS_PRESET_COUNT; ++index) { if (m_fpsPresetLabels[index]) { m_fpsPresetLabels[index]->setVisible(mainShown); } }
        if (m_simplePane && m_simplePane->isVisible() != simplePage) { m_simplePane->setVisible(simplePage); }
        if (simplePage) {
            refreshSimple();
            return;
        }
        int const percent = fps::resolution();
        auto const mode = fps::filter();
        bool const msaaOn = fps::msaa();
        bool const msaaOk = fps::msaaSupported();
        std::string const signature = fmt::format("{}|{}|{}|{}", percent, static_cast<int>(mode), msaaOn, msaaOk);
        bool const redraw = signature != m_fpsSignature;
        if (redraw) {
            m_fpsSignature = signature;
            glass::clear(m_fpsBar);
        }

        for (int index = 0; index < FPS_CHIP_COUNT; ++index) {
            bool const isMsaa = index == 3;
            bool const on = isMsaa ? msaaOn : static_cast<int>(mode) == index;
            std::string text = isMsaa
                ? std::string(!msaaOk ? "msaa 4x n/a" : (msaaOn ? "msaa 4x on" : "msaa 4x off"))
                : std::string(fps::filterName(static_cast<fps::Filter>(index)));
            if (redraw) {
                drawCurvedRect(m_fpsBar, fpsChipRect(index), 8.f,
                    on ? color4(accentColor(), 52) : panelTint(8), on ? color4(accentColor(), 170) : panelTint(26), 1.f);
            }
            spamSetText(m_fpsChipLabels[index], text, 0.56f, SPAM_COL_W - 14.f);
            if (m_fpsChipLabels[index] && redraw) {
                m_fpsChipLabels[index]->setColor(on ? onSurfaceStrong() : softTextColor());
            }
        }

        if (redraw) {
            drawCurvedRect(m_fpsBar, fpsResRect(), 8.f, panelTint(8), panelTint(26), 1.f);
            for (int which = 0; which < 2; ++which) {
                drawCurvedRect(m_fpsBar, fpsResBtnRect(which == 1), 6.f, color4(accentColor(), 34), color4(accentColor(), 130), 1.f);
            }
        }
        spamSetText(m_fpsResName, "resolution", 0.48f, SPAM_COL_W * 2.f);
        spamSetText(m_fpsResValue, fmt::format("{}%", percent), 0.52f, SPAM_COL_W * 2.f - 84.f);

        for (int index = 0; index < FPS_PRESET_COUNT; ++index) {
            bool const on = percent == FPS_PRESETS[index];
            if (redraw) {
                drawCurvedRect(m_fpsBar, fpsPresetRect(index), 8.f,
                    on ? color4(accentColor(), 52) : panelTint(8), on ? color4(accentColor(), 170) : panelTint(26), 1.f);
                if (m_fpsPresetLabels[index]) {
                    m_fpsPresetLabels[index]->setColor(on ? onSurfaceStrong() : softTextColor());
                }
            }
        }

        if (m_fpsDescLabel) {
            bool const es = uiSpanish();
            char const* text = "";
            switch (mode) {
                case fps::Filter::Pixelated:
                    text = es ? "pixelado: píxeles duros y bordes nítidos, look retro" : "pixelated: hard square pixels and sharp edges, retro look";
                    break;
                case fps::Filter::Mixed:
                    text = es ? "mixto: combina la imagen suave con los píxeles duros" : "mixed: blends the smooth image with hard pixels";
                    break;
                default:
                    text = es ? "borroso: suaviza la imagen de baja resolución, se ve más limpia" : "blurry: smooths the low resolution image so it looks cleaner";
                    break;
            }
            spamSetText(m_fpsDescLabel, text, 0.44f, SPAM_INNER_W - 4.f);
        }
        if (m_fpsTipLabel) {
            bool const es = uiSpanish();
            int const pixels = percent * percent / 100;
            std::string tip = percent >= fps::RESOLUTION_MAX
                ? std::string(es ? "calidad completa: no se reduce nada" : "full quality: nothing is lowered")
                : (es ? fmt::format("dibujando {}% de los píxeles: menos píxeles, más fps", pixels)
                      : fmt::format("drawing {}% of the pixels: fewer pixels, more fps", pixels));
            spamSetText(m_fpsTipLabel, tip, 0.44f, SPAM_INNER_W - 4.f);
        }

        if (m_fpsStatusLabel) {
            std::string text;
            ccColor3B color = faintTextColor();
            if (percent >= fps::RESOLUTION_MAX && !msaaOn) {
                text = "full resolution";
            }
            else {
                text = fmt::format("{}% / {}{}", percent, loc(fps::filterName(mode)), msaaOn ? " / msaa 4x" : "");
                color = accentColor();
            }
            spamSetText(m_fpsStatusLabel, text, 0.58f, 300.f);
            auto const current = m_fpsStatusLabel->getColor();
            if (current.r != color.r || current.g != color.g || current.b != color.b) {
                m_fpsStatusLabel->setColor(color);
            }
        }
    }

    void AfterflowOverlay::refreshFpsSwitch() {
        if (!m_fpsSwitchBar) {
            return;
        }
        bool const es = uiSpanish();
        bool const master = simple::masterOn();
        std::string const signature = fmt::format("{}|{}|{}", m_fpsPage, master, es);
        bool const redraw = signature != m_fpsSwitchSignature;
        if (redraw) {
            m_fpsSwitchSignature = signature;
            glass::clear(m_fpsSwitchBar);
            for (int index = 0; index < 2; ++index) {
                bool const on = m_fpsPage == index;
                drawCurvedRect(m_fpsSwitchBar, fpsSwitchRect(index), 8.f,
                    on ? color4(accentColor(), 52) : panelTint(8), on ? color4(accentColor(), 170) : panelTint(26), 1.f);
                if (m_fpsSwitchLabels[index]) {
                    m_fpsSwitchLabels[index]->setColor(on ? onSurfaceStrong() : softTextColor());
                }
            }
        }
        spamSetText(m_fpsSwitchLabels[0], es ? "resolución" : "resolution", 0.54f, SPAM_COL_W * 2.f - 16.f);
        std::string const simpleText = es
            ? (master ? "modo simple: on" : "modo simple: off")
            : (master ? "simple mode: on" : "simple mode: off");
        spamSetText(m_fpsSwitchLabels[1], simpleText, 0.54f, SPAM_COL_W * 2.f - 16.f);
    }

    void AfterflowOverlay::refreshSimple() {
        if (!m_simpleBar || !m_simplePane) {
            return;
        }
        bool const es = uiSpanish();
        bool const master = simple::masterOn();
        std::string signature = fmt::format("{}|{}", master, es);
        for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) {
            signature += simple::optionOn(index) ? '1' : '0';
        }
        bool const redraw = signature != m_simpleSignature;
        if (redraw) {
            m_simpleSignature = signature;
            glass::clear(m_simpleBar);
            drawCurvedRect(m_simpleBar, simpleMasterRect(), 8.f,
                master ? color4(accentColor(), 70) : panelTint(8), master ? color4(accentColor(), 200) : panelTint(26), 1.f);
            for (int which = 0; which < 2; ++which) {
                drawCurvedRect(m_simpleBar, simpleBulkRect(which), 8.f, color4(accentColor(), 34), color4(accentColor(), 130), 1.f);
            }
            for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) {
                bool const on = simple::optionOn(index);
                drawCurvedRect(m_simpleBar, simpleOptRect(index), 8.f,
                    on ? color4(accentColor(), master ? 52 : 24) : panelTint(8),
                    on ? color4(accentColor(), master ? 170 : 90) : panelTint(26), 1.f);
                if (m_simpleOptLabels[index]) {
                    m_simpleOptLabels[index]->setColor(on ? onSurfaceStrong() : softTextColor());
                }
            }
            if (m_simpleMasterLabel) {
                m_simpleMasterLabel->setColor(master ? onSurfaceStrong() : softTextColor());
            }
            for (int which = 0; which < 2; ++which) {
                if (m_simpleBulkLabels[which]) {
                    m_simpleBulkLabels[which]->setColor(onSurfaceStrong());
                }
            }
        }

        static char const* const namesEn[SIMPLE_OPT_COUNT] = {
            "no player particles", "no effect particles", "no level particles", "no icon trail", "no fade trail",
            "hide wave trail", "no rings", "no impacts", "no spawn fx", "better culling",
        };
        static char const* const namesEs[SIMPLE_OPT_COUNT] = {
            "sin partículas jugador", "sin partículas efectos", "sin partículas nivel", "sin trail icono", "sin trail fade",
            "ocultar wave", "sin anillos", "sin impactos", "sin spawn fx", "mejor culling",
        };
        spamSetText(m_simpleMasterLabel, es ? (master ? "modo simple: on" : "modo simple: off")
                                            : (master ? "simple mode: on" : "simple mode: off"), 0.62f, SPAM_COL_W * 2.f - 16.f);
        spamSetText(m_simpleBulkLabels[0], es ? "todo menos wave" : "all but wave", 0.54f, SPAM_COL_W - 12.f);
        spamSetText(m_simpleBulkLabels[1], es ? "ninguno" : "none", 0.54f, SPAM_COL_W - 12.f);
        for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) {
            bool const on = simple::optionOn(index);
            std::string const state = es ? (on ? " sí" : " no") : (on ? " on" : " off");
            spamSetText(m_simpleOptLabels[index], std::string(es ? namesEs[index] : namesEn[index]) + ":" + state, 0.52f, SPAM_COL_W - 12.f);
        }

        int const active = simple::optionsOnCount();
        bool const waveHidden = simple::optionOn(static_cast<int>(simple::Opt::WaveTrail));
        std::string line1;
        if (master) {
            line1 = es ? fmt::format("modo simple activo: {} de {} opciones se aplican mientras juegas", active, SIMPLE_OPT_COUNT)
                       : fmt::format("simple mode is on: {} of {} options apply while you play", active, SIMPLE_OPT_COUNT);
        }
        else {
            line1 = es ? "modo simple apagado: actívalo arriba para aplicar las opciones elegidas"
                       : "simple mode is off: turn it on above to apply the options you picked";
        }
        std::string const line2 = waveHidden
            ? std::string(es ? "el trail del wave está oculto: toca ocultar wave otra vez para verlo"
                             : "the wave trail is hidden: tap hide wave trail again to see it")
            : std::string(es ? "el trail del wave se queda visible porque es muy útil para jugar"
                             : "the wave trail stays visible because it is very useful to play");
        std::string const line3 = es ? "cada opción se activa sola o junto a otras. las partículas vuelven al reiniciar el nivel"
                                     : "every option works alone or together. particles come back when you restart the level";
        spamSetText(m_simpleInfoLabels[0], line1, 0.44f, SPAM_INNER_W - 4.f);
        spamSetText(m_simpleInfoLabels[1], line2, 0.44f, SPAM_INNER_W - 4.f);
        spamSetText(m_simpleInfoLabels[2], line3, 0.44f, SPAM_INNER_W - 4.f);

        if (m_fpsStatusLabel) {
            std::string const text = master
                ? fmt::format("{} {}/{}", es ? "modo simple" : "simple mode", active, SIMPLE_OPT_COUNT)
                : std::string(es ? "modo simple apagado" : "simple mode off");
            spamSetText(m_fpsStatusLabel, text, 0.58f, 300.f);
            ccColor3B const color = master ? accentColor() : faintTextColor();
            auto const current = m_fpsStatusLabel->getColor();
            if (current.r != color.r || current.g != color.g || current.b != color.b) {
                m_fpsStatusLabel->setColor(color);
            }
        }
    }

    void AfterflowOverlay::refresh() {
        if (!m_deck) {
            return;
        }
        refreshSpam();
        refreshFps();
        if (m_mini) {
            m_mini->refresh();
        }

        ccColor3B live = state.isEnabled ? accentColor() : warningColor();

        if (m_stageIndexLabel) {
            locSet(m_stageIndexLabel, fmt::format("{:02}/{:02}", state.stageIndex + 1, stageTotalCount()).c_str());
            m_stageIndexLabel->setColor(live);
        }
        if (m_stageNameLabel) {
            locSet(m_stageNameLabel, stageTitleAt(state.stageIndex).c_str());
            m_stageNameLabel->setColor(state.isEnabled ? onSurfaceStrong() : warningColor());
        }
        if (m_stageDescriptionLabel) {
            auto description = state.isEnabled
                ? fmt::format("{} ticks all  /  {} ticks wave", state.ticksAllModes, state.ticksWaveMode)
                : std::string("raw input / stage disabled");
            locSet(m_stageDescriptionLabel, description.c_str());
            m_stageDescriptionLabel->setColor(state.isEnabled ? softTextColor() : warningColor());
        }

        if (m_statusLabel) {
            locSet(m_statusLabel, state.isEnabled ? "buffer on" : "buffer off");
            m_statusLabel->setColor(state.isEnabled ? (lightSurface() ? softTextColor() : secondaryColor()) : warningColor());

            float labelWidth = m_statusLabel->getContentSize().width * m_statusLabel->getScale();
            float pillWidth = labelWidth + 36.f;
            float pillX = HELP_X - 12.f - pillWidth;
            float centerY = HEADER_Y;
            m_statusLabel->setPosition(CCPoint(pillX + 24.f, centerY));

            if (m_statusBeacon) {
                glass::clear(m_statusBeacon);
                drawCurvedRect(
                    m_statusBeacon,
                    CCRect(pillX, centerY - STATUS_HEIGHT * 0.5f, pillWidth, STATUS_HEIGHT),
                    7.f,
                    panelTint(8),
                    panelTint(20),
                    1.f
                );
                m_statusBeacon->drawCircle(CCPoint(pillX + 13.f, centerY), 6.f, color4(live, 34), 0.f, color4(0, 0, 0, 0), 18);
                m_statusBeacon->drawCircle(CCPoint(pillX + 13.f, centerY), 3.4f, color4(live, 255), 0.f, color4(0, 0, 0, 0), 16);
            }
        }

        if (m_stageTrack) {
            glass::clear(m_stageTrack);
            drawCurvedRect(
                m_stageTrack,
                CCRect(STAGE_TRACK_X, STAGE_TRACK_Y, STAGE_TRACK_WIDTH, STAGE_TRACK_HEIGHT),
                8.f,
                panelTint(7),
                panelTint(14),
                1.f
            );

            bool selectedAvailable = stageEnabledAt(state.stageIndex);
            ccColor3B selectedTint = selectedAvailable ? accentColor() : warningColor();
            drawCurvedRect(
                m_stageTrack,
                stageCellRect(state.stageIndex),
                6.f,
                color4(selectedTint, 48),
                color4(selectedTint, 150),
                1.f
            );

            for (int index = 0; index < stageTotalCount(); ++index) {
                auto* nameLabel = m_stageNameLabels[index];
                if (!nameLabel) {
                    continue;
                }
                bool isSelected = index == state.stageIndex;
                bool isAvailable = stageEnabledAt(index);
                nameLabel->setColor(isSelected ? onSurfaceStrong() : (isAvailable ? softTextColor() : warningColor()));
                nameLabel->setOpacity(isSelected ? 255 : 205);
            }

            auto* customStage = customStageFor(state.stageIndex);
            bool const isCustomSelected = customStage != nullptr;
            bool const showStageTab = m_activeTab == 1;

            int shownAll = state.isEnabled ? state.ticksAllModes : 0;
            int shownWave = state.isEnabled ? state.ticksWaveMode : 0;
            int barMax = isCustomSelected ? CUSTOM_TICKS_MAX : std::max({ 40, shownAll, shownWave });

            float const barHeight = 8.f;
            m_barTarget[0] = static_cast<float>(shownAll);
            m_barTarget[1] = static_cast<float>(shownWave);
            for (int barIndex = 0; barIndex < 2; ++barIndex) {
                if (m_barShown[barIndex] < 0.f || m_draggingSlider || !m_isOpen) {
                    m_barShown[barIndex] = m_barTarget[barIndex];
                }
            }
            auto drawBar = [&](int barIndex, float y, ccColor3B tint) {
                float const ticks = m_barShown[barIndex];
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(STAGE_BAR_X, y - barHeight * 0.5f, STAGE_BAR_WIDTH, barHeight),
                    3.5f,
                    color4(0, 0, 0, 70),
                    panelTint(22),
                    1.f
                );
                if (ticks > 0.5f) {
                    float ratio = std::clamp(ticks / static_cast<float>(barMax), 0.03f, 1.f);
                    if (isCustomSelected) {
                        ratio = std::clamp(
                            (ticks - static_cast<float>(CUSTOM_TICKS_MIN)) / static_cast<float>(CUSTOM_TICKS_MAX - CUSTOM_TICKS_MIN),
                            0.f, 1.f
                        );
                    }
                    float fillWidth = std::max(8.f, STAGE_BAR_WIDTH * ratio);
                    drawCurvedRect(
                        m_stageTrack,
                        CCRect(STAGE_BAR_X - 1.5f, y - barHeight * 0.5f - 2.5f, fillWidth + 3.f, barHeight + 5.f),
                        5.f,
                        color4(tint, 38),
                        color4(0, 0, 0, 0),
                        0.f
                    );
                    drawCurvedRect(
                        m_stageTrack,
                        CCRect(STAGE_BAR_X, y - barHeight * 0.5f, fillWidth, barHeight),
                        3.5f,
                        color4(tint, 255),
                        color4(tint, 255),
                        1.f
                    );
                    if (fillWidth > 10.f) {
                        drawCurvedRect(
                            m_stageTrack,
                            CCRect(STAGE_BAR_X + 3.f, y - 1.25f, fillWidth - 6.f, 2.5f),
                            1.2f,
                            color4(255, 255, 255, 120),
                            color4(0, 0, 0, 0),
                            0.f
                        );
                    }
                    if (isCustomSelected) {
                        float knobX = STAGE_BAR_X + STAGE_BAR_WIDTH * ratio;
                        drawCurvedRect(
                            m_stageTrack,
                            CCRect(knobX - 5.f, y - 11.f, 10.f, 22.f),
                            4.f,
                            color4(tint, 55),
                            color4(0, 0, 0, 0),
                            0.f
                        );
                        drawCurvedRect(
                            m_stageTrack,
                            CCRect(knobX - 3.f, y - 9.f, 6.f, 18.f),
                            2.8f,
                            color4(235, 255, 250, 255),
                            color4(tint, 255),
                            1.f
                        );
                    }
                }
            };
            drawBar(0, STAGE_TIMING_ALL_Y, live);
            drawBar(1, STAGE_TIMING_WAVE_Y, live);

            for (int row = 0; row < 2; ++row) {
                drawCurvedRect(
                    m_stageTrack,
                    tickValueRect(row),
                    6.f,
                    panelTint(8),
                    panelTint(24),
                    1.f
                );
                if (m_tickValueLabels[row]) {
                    int ticks = row == 0 ? shownAll : shownWave;
                    m_tickValueLabels[row]->setScale(0.62f * getUIFontScale());
                    locSet(m_tickValueLabels[row], state.isEnabled ? fmt::format("{}t", ticks).c_str() : "off");
                    m_tickValueLabels[row]->setColor(state.isEnabled ? onSurfaceStrong() : warningColor());
                    fitLabelToWidth(m_tickValueLabels[row], TICK_VALUE_W - 10.f);
                    m_tickValueLabels[row]->setVisible(showStageTab && !isCustomSelected);
                }
                if (auto* tickInput = m_tickInputs[row]) {
                    bool inputShown = showStageTab && isCustomSelected;
                    tickInput->setVisible(inputShown);
                    if (inputShown && row != m_editingRow) {
                        auto wanted = fmt::format("{}", row == 0 ? customStage->ticksAll : customStage->ticksWave);
                        if (tickInput->getString() != wanted) {
                            m_suppressTickInput = true;
                            locSet(tickInput, wanted);
                            m_suppressTickInput = false;
                        }
                    }
                    if (!inputShown && m_editingRow == row) {
                        endTickEdit();
                    }
                }
            }

            for (int row = 0; row < 2; ++row) {
                int ticks = isCustomSelected ? (row == 0 ? customStage->ticksAll : customStage->ticksWave) : 0;
                for (int which = 0; which < 4; ++which) {
                    auto* glyph = m_tickBtnLabels[row * 4 + which];
                    if (glyph) {
                        glyph->setVisible(showStageTab && isCustomSelected);
                    }
                    if (!isCustomSelected) {
                        continue;
                    }
                    bool atLimit = (which < 2) ? ticks <= CUSTOM_TICKS_MIN : ticks >= CUSTOM_TICKS_MAX;
                    drawCurvedRect(
                        m_stageTrack,
                        tickButtonRect(row, which),
                        6.f,
                        color4(accentColor(), atLimit ? 8 : 30),
                        color4(accentColor(), atLimit ? 40 : 95),
                        1.f
                    );
                    if (glyph) {
                        glyph->setOpacity(atLimit ? 90 : 255);
                    }
                }
            }

            {
                ccColor3B const orbTint = { 255, 205, 70 };
                bool const orbSwitchOn = state.orbBufferEnabled;
                float const orbLive = state.isEnabled ? 1.f : 0.45f;
                auto orbAlpha = [&](int value) { return static_cast<int>(static_cast<float>(value) * orbLive); };
                int const orbTicks = state.orbBufferTicks;

                m_barTarget[2] = static_cast<float>(orbTicks);
                if (m_barShown[2] < 0.f || m_draggingSlider || !m_isOpen) {
                    m_barShown[2] = m_barTarget[2];
                }

                if (orbSwitchOn) {
                    auto glow = orbCardRect();
                    drawCurvedRect(
                        m_stageTrack,
                        CCRect(glow.origin.x - 3.f, glow.origin.y - 3.f, glow.size.width + 6.f, glow.size.height + 6.f),
                        12.f,
                        color4(orbTint, orbAlpha(34)),
                        color4(0, 0, 0, 0),
                        0.f
                    );
                }
                drawCurvedRect(
                    m_stageTrack,
                    orbCardRect(),
                    10.f,
                    color4(orbTint, orbAlpha(orbSwitchOn ? 30 : 12)),
                    color4(orbTint, orbAlpha(orbSwitchOn ? 210 : 95)),
                    1.f
                );

                auto switchRect = orbSwitchRect();
                drawCurvedRect(
                    m_stageTrack,
                    switchRect,
                    9.f,
                    orbSwitchOn ? color4(orbTint, orbAlpha(235)) : panelTint(22),
                    orbSwitchOn ? color4(orbTint, orbAlpha(255)) : panelTint(40),
                    1.f
                );
                float const knobX = orbSwitchOn ? switchRect.getMaxX() - 9.f : switchRect.getMinX() + 9.f;
                m_stageTrack->drawCircle(CCPoint(knobX, switchRect.getMidY()), 6.4f,
                    color4(255, 250, 235, 255), 0.f, color4(0, 0, 0, 0), 16);
                if (m_orbSwitchLabel) {
                    locSet(m_orbSwitchLabel, orbSwitchOn ? "on" : "off");
                    m_orbSwitchLabel->setColor(orbSwitchOn ? ccColor3B{ 40, 28, 0 } : softTextColor());
                    m_orbSwitchLabel->setPositionX(orbSwitchOn ? switchRect.getMinX() + 10.f : switchRect.getMaxX() - 11.f);
                }
                if (m_orbNameLabel) {
                    m_orbNameLabel->setColor(orbSwitchOn ? orbTint : softTextColor());
                    m_orbNameLabel->setOpacity(static_cast<GLubyte>(orbSwitchOn ? 255 : 210));
                }

                float const orbBarHeight = 8.f;
                float const orbY = STAGE_TIMING_ORB_Y;
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(STAGE_BAR_X, orbY - orbBarHeight * 0.5f, STAGE_BAR_WIDTH, orbBarHeight),
                    3.5f,
                    color4(0, 0, 0, 70),
                    panelTint(22),
                    1.f
                );
                float const safeX = STAGE_BAR_X + STAGE_BAR_WIDTH * (static_cast<float>(CUSTOM_TICKS_SAFE) / static_cast<float>(ORB_BUFFER_MAX));
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(safeX - 0.75f, orbY - 7.f, 1.5f, 14.f),
                    0.7f,
                    color4(warningColor(), orbAlpha(120)),
                    color4(0, 0, 0, 0),
                    0.f
                );
                float const orbRatio = std::clamp(m_barShown[2] / static_cast<float>(ORB_BUFFER_MAX), 0.f, 1.f);
                float const orbFill = std::max(6.f, STAGE_BAR_WIDTH * orbRatio);
                int const fillAlpha = orbSwitchOn ? 255 : 95;
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(STAGE_BAR_X - 1.5f, orbY - orbBarHeight * 0.5f - 2.5f, orbFill + 3.f, orbBarHeight + 5.f),
                    5.f,
                    color4(orbTint, orbAlpha(orbSwitchOn ? 44 : 14)),
                    color4(0, 0, 0, 0),
                    0.f
                );
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(STAGE_BAR_X, orbY - orbBarHeight * 0.5f, orbFill, orbBarHeight),
                    3.5f,
                    color4(orbTint, orbAlpha(fillAlpha)),
                    color4(orbTint, orbAlpha(fillAlpha)),
                    1.f
                );
                float const orbKnobX = STAGE_BAR_X + STAGE_BAR_WIDTH * orbRatio;
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(orbKnobX - 5.f, orbY - 11.f, 10.f, 22.f),
                    4.f,
                    color4(orbTint, orbAlpha(orbSwitchOn ? 60 : 24)),
                    color4(0, 0, 0, 0),
                    0.f
                );
                drawCurvedRect(
                    m_stageTrack,
                    CCRect(orbKnobX - 3.f, orbY - 9.f, 6.f, 18.f),
                    2.8f,
                    color4(255, 250, 235, orbAlpha(255)),
                    color4(orbTint, orbAlpha(255)),
                    1.f
                );

                drawCurvedRect(
                    m_stageTrack,
                    tickValueRect(2),
                    6.f,
                    panelTint(8),
                    color4(orbTint, orbAlpha(orbSwitchOn ? 150 : 60)),
                    1.f
                );
                if (m_tickValueLabels[2]) {
                    m_tickValueLabels[2]->setVisible(false);
                }
                if (auto* orbInput = m_tickInputs[2]) {
                    orbInput->setVisible(showStageTab);
                    if (showStageTab && m_editingRow != 2) {
                        auto wanted = fmt::format("{}", orbTicks);
                        if (orbInput->getString() != wanted) {
                            m_suppressTickInput = true;
                            locSet(orbInput, wanted);
                            m_suppressTickInput = false;
                        }
                    }
                    if (!showStageTab && m_editingRow == 2) {
                        endTickEdit();
                    }
                }
                for (int which = 0; which < 4; ++which) {
                    bool const atLimit = (which < 2) ? orbTicks <= 0 : orbTicks >= ORB_BUFFER_MAX;
                    drawCurvedRect(
                        m_stageTrack,
                        tickButtonRect(2, which),
                        6.f,
                        color4(orbTint, orbAlpha(atLimit ? 8 : (orbSwitchOn ? 44 : 20))),
                        color4(orbTint, orbAlpha(atLimit ? 40 : (orbSwitchOn ? 160 : 75))),
                        1.f
                    );
                    if (auto* glyph = m_tickBtnLabels[8 + which]) {
                        glyph->setVisible(showStageTab);
                        glyph->setColor(orbTint);
                        glyph->setOpacity(static_cast<GLubyte>(atLimit ? 90 : (orbSwitchOn ? 255 : 170)));
                    }
                }
            }

            bool canAddCustom = stageTotalCount() - STAGE_TABLE_SIZE < CUSTOM_STAGE_LIMIT;
            drawCurvedRect(
                m_stageTrack,
                customAddRect(),
                6.f,
                color4(accentColor(), canAddCustom ? 30 : 8),
                color4(accentColor(), canAddCustom ? 95 : 40),
                1.f
            );
            if (m_customAddLabel) {
                m_customAddLabel->setOpacity(canAddCustom ? 255 : 90);
                m_customAddLabel->setVisible(showStageTab);
            }
            if (isCustomSelected) {
                drawCurvedRect(
                    m_stageTrack,
                    customRemoveRect(),
                    6.f,
                    color4(warningColor(), 26),
                    color4(warningColor(), 95),
                    1.f
                );
            }
            if (m_customRemoveLabel) {
                m_customRemoveLabel->setVisible(showStageTab && isCustomSelected);
            }
            if (showStageTab && !isMobileHost()) {
                drawCurvedRect(
                    m_stageTrack,
                    stageKeyRect(),
                    6.f,
                    color4(accentColor(), g_stageKeyCapture ? 52 : 16),
                    color4(accentColor(), g_stageKeyCapture ? 190 : 90),
                    1.f
                );
            }
            if (m_stageKeyLabel) {
                m_stageKeyLabel->setVisible(showStageTab && !isMobileHost());
                m_stageKeyLabel->setScale(0.58f * getUIFontScale());
                locSet(m_stageKeyLabel, fmt::format("key {}", stageKeyText(state.stageIndex)).c_str());
                fitLabelToWidth(m_stageKeyLabel, stageKeyRect().size.width - 16.f);
            }

            if (m_stageTimingLabels[2]) {
                bool const overSafeTicks = (isCustomSelected
                    && (customStage->ticksAll > CUSTOM_TICKS_SAFE || customStage->ticksWave > CUSTOM_TICKS_SAFE))
                    || (state.orbBufferEnabled && state.orbBufferTicks > CUSTOM_TICKS_SAFE);
                m_stageTimingLabels[2]->setColor(overSafeTicks ? warningColor() : faintTextColor());
                if (g_stageKeyCapture) {
                    m_stageTimingLabels[2]->setColor(accentColor());
                    locSet(m_stageTimingLabels[2], "waiting for key press...  esc cancels, backspace clears");
                }
                else if (!state.isEnabled) {
                    locSet(m_stageTimingLabels[2], "raw input, nothing is buffered");
                }
                else if (overSafeTicks) {
                    locSet(m_stageTimingLabels[2], fmt::format("warning: over {} ticks may lag or work worse than {}", CUSTOM_TICKS_SAFE, CUSTOM_TICKS_SAFE).c_str());
                }
                else if (isCustomSelected) {
                    locSet(m_stageTimingLabels[2], fmt::format("tune each delay with -5 / -1 / +1 / +5, up to {} ticks", CUSTOM_TICKS_MAX).c_str());
                }
                else if (canAddCustom) {
                    locSet(m_stageTimingLabels[2], "tap + custom to make an editable copy of this stage");
                }
                else {
                    locSet(m_stageTimingLabels[2], "custom stage limit reached");
                }
                m_stageTimingLabels[2]->setScale(0.60f * getUIFontScale());
                float const hintRight = CONTENT_RIGHT - 22.f - ADVANTAGE_LABEL_WIDTH - 10.f;
                fitLabelToWidth(m_stageTimingLabels[2], hintRight - (LOG_X + 22.f));
            }

            if (m_stageTimingLabels[3]) {
                int const gainTicks = advantageDisplayTicks();
                bool const gainOver = gainTicks > CUSTOM_TICKS_SAFE;
                m_stageTimingLabels[3]->setVisible(showStageTab);
                m_stageTimingLabels[3]->setColor(gainOver ? warningColor() : ccColor3B{ 255, 205, 70 });
                m_stageTimingLabels[3]->setScale(0.72f * getUIFontScale());
                locSet(m_stageTimingLabels[3], fmt::format("{} {:.2f}s", tr2("advantage", "ventaja"), static_cast<double>(gainTicks) / ADVANTAGE_TICKS_PER_SECOND));
                fitLabelToWidth(m_stageTimingLabels[3], ADVANTAGE_LABEL_WIDTH);
            }
        }

        if (m_stageTimingLabels[0]) {
            m_stageTimingLabels[0]->setColor(state.isEnabled ? softTextColor() : warningColor());
        }
        if (m_stageTimingLabels[1]) {
            m_stageTimingLabels[1]->setColor(state.isEnabled ? softTextColor() : warningColor());
        }

        auto logs = recentLogSnapshot();
        if (logs.size() != m_logLastCount) {
            float const delta = static_cast<float>(logs.size()) - static_cast<float>(m_logLastCount);
            if (m_logScroll > 0.f) {
                m_logScroll = std::max(0.f, m_logScroll + delta);
            }
            if (m_logViewScroll > 0.f) {
                m_logViewScroll = std::max(0.f, m_logViewScroll + delta);
            }
            m_logLastCount = logs.size();
        }
        int const logTotal = static_cast<int>(logs.size());
        int const paneMax = std::max(0, logTotal - LOG_LINE_COUNT);
        m_logScroll = std::clamp(m_logScroll, 0.f, static_cast<float>(paneMax));
        int const paneScroll = static_cast<int>(std::lround(m_logScroll));
        int const viewMax = std::max(0, logTotal - LOG_VIEW_LINE_COUNT);
        m_logViewScroll = std::clamp(m_logViewScroll, 0.f, static_cast<float>(viewMax));
        int const viewScroll = static_cast<int>(std::lround(m_logViewScroll));

        if (m_activityCountLabel) {
            m_activityCountLabel->setScale(0.62f * getUIFontScale());
            auto entryWord = logs.size() == 1 ? "event" : "events";
            std::string countText = fmt::format("/ {} {}", logs.size(), entryWord);
            if (paneScroll > 0) {
                countText += fmt::format(" - back {}", paneScroll);
            }
            locSet(m_activityCountLabel, countText.c_str());
            float natural = m_activityCountLabel->getContentSize().width * m_activityCountLabel->getScale();
            float right = m_activityCountLabel->getPositionX() + natural;
            float const limit = SAFE_MODE_X - 12.f;
            if (right > limit && natural > 0.f) {
                float available = limit - m_activityCountLabel->getPositionX();
                if (available > 8.f) {
                    m_activityCountLabel->setScale(m_activityCountLabel->getScale() * available / natural);
                }
            }
        }

        if (m_logHighlight) {
            glass::clear(m_logHighlight);
            if (!logs.empty() && paneScroll == 0) {
                float latestY = LOG_LINE_START_Y - static_cast<float>(LOG_LINE_COUNT - 1) * LOG_LINE_STEP;
                drawCurvedRect(
                    m_logHighlight,
                    CCRect(LOG_X + 8.f, latestY - 10.f, LOG_WIDTH - 16.f, 20.f),
                    4.f,
                    color4(accentColor(), 16),
                    color4(0, 0, 0, 0),
                    0.f
                );
            }
            drawLogScrollbar(
                m_logHighlight,
                CCRect(LOG_X + LOG_WIDTH - 15.f, LOG_PANE_BOTTOM + 2.f, 3.f, LOG_PANE_TOP - LOG_PANE_BOTTOM - 4.f),
                logTotal,
                LOG_LINE_COUNT,
                m_logScroll
            );
        }

        renderLogRows(m_activityLines, LOG_LINE_COUNT, logs, paneScroll, LOG_WIDTH - 130.f, 0.96f * getUIFontScale(), true);
        if (logs.empty() && m_activityLines[0]) {
            auto* line = m_activityLines[0];
            fitLogLine(line, "> no activity yet / inputs will appear here", LOG_WIDTH - 130.f);
            line->setColor(faintTextColor());
        }

        if (m_logLayer) {
            renderLogRows(m_logViewLines, LOG_VIEW_LINE_COUNT, logs, viewScroll, LOG_VIEW_CARD_WIDTH - 70.f, LOG_VIEW_LINE_SCALE * getUIFontScale(), true);
            if (logs.empty() && m_logViewLines[0]) {
                auto* line = m_logViewLines[0];
                fitLogLine(line, "> no activity yet / inputs will appear here", LOG_VIEW_CARD_WIDTH - 70.f);
                line->setColor(faintTextColor());
            }
            if (m_logViewCountLabel) {
                auto entryWord = logs.size() == 1 ? "event" : "events";
                std::string countText = fmt::format("{} {}", logs.size(), entryWord);
                if (viewScroll > 0) {
                    countText += fmt::format(" - back {}", viewScroll);
                }
                locSet(m_logViewCountLabel, countText.c_str());
            }
            if (m_logViewBar) {
                glass::clear(m_logViewBar);
                drawLogScrollbar(
                    m_logViewBar,
                    CCRect(LOG_VIEW_CARD_WIDTH - 20.f, 20.f, 3.f, LOG_VIEW_CARD_HEIGHT - 100.f),
                    logTotal,
                    LOG_VIEW_LINE_COUNT,
                    m_logViewScroll
                );
            }
        }

        bool const glowOn = getUIGlow();
        bool const glassOn = getUIGlass();
        bool const potatoOn = potatoMode();
        if (m_settingsValueLabels[0]) {
            locSet(m_settingsValueLabels[0], glowOn ? "on" : "off");
            m_settingsValueLabels[0]->setColor(glowOn ? accentColor() : faintTextColor());
        }
        if (m_settingsValueLabels[1]) {
            locSet(m_settingsValueLabels[1], fmt::format("{}%", std::lround(getUIPanelScale() * 100.f)).c_str());
            m_settingsValueLabels[1]->setColor(onSurfaceStrong());
        }
        if (m_settingsValueLabels[2]) {
            locSet(m_settingsValueLabels[2], fmt::format("{}%", std::lround(std::clamp(
                static_cast<float>(Mod::get()->getSettingValue<double>("ui-font-scale")), FONT_SCALE_MIN, FONT_SCALE_MAX) * 100.f)).c_str());
            m_settingsValueLabels[2]->setColor(onSurfaceStrong());
        }
        if (m_settingsValueLabels[3]) {
            locSet(m_settingsValueLabels[3], potatoOn ? "potato" : (glassOn ? "glass" : "classic"));
            m_settingsValueLabels[3]->setColor((potatoOn || glassOn) ? accentColor() : faintTextColor());
        }
        if (m_themeValueLabel) {
            ccColor3B const primary = getUIPrimaryColor();
            char const* themeName = "";
            for (int index = 0; index < THEME_COUNT; ++index) {
                ccColor3B const candidate = hexColor(THEMES[index].primary);
                if (candidate.r == primary.r && candidate.g == primary.g && candidate.b == primary.b) {
                    themeName = THEMES[index].name;
                    break;
                }
            }
            locSet(m_themeValueLabel, themeName);
            m_themeValueLabel->setColor(themeName[0] ? accentColor() : faintTextColor());
        }

        int const modeNow = activeModeIndex();
        for (int index = 0; index < MODE_TICK_COUNT; ++index) {
            int const ticks = modeTicksAt(index);
            if (m_modeTickValueLabels[index]) {
                locSet(m_modeTickValueLabels[index], ticks > 0 ? fmt::format("{}t", ticks).c_str() : "auto");
                m_modeTickValueLabels[index]->setColor(ticks > 0 ? onSurfaceStrong() : faintTextColor());
            }
            if (auto* icon = m_modeTickIcons[index]) {
                bool const isActive = index == modeNow;
                float const baseScale = modeTickIconRect(index).size.width / 40.f;
                icon->setOpacity(isActive ? 255 : 150);
                icon->setScale(baseScale * (isActive ? 1.14f : 1.f));
            }
        }

        int activeMode = -1;
        if (auto* manager = GameManager::get()) {
            if (auto* playLayer = manager->m_playLayer) {
                if (auto* player = playLayer->m_player1) {
                    if (player->m_isShip) { activeMode = 1; }
                    else if (player->m_isBall) { activeMode = 2; }
                    else if (player->m_isBird) { activeMode = 3; }
                    else if (player->m_isDart) { activeMode = 4; }
                    else if (player->m_isRobot) { activeMode = 5; }
                    else if (player->m_isSpider) { activeMode = 6; }
                    else if (player->m_isSwing) { activeMode = 7; }
                    else { activeMode = 0; }
                }
            }
        }
        for (int index = 0; index < static_cast<int>(m_modeIcons.size()); ++index) {
            auto* icon = m_modeIcons[index];
            if (!icon) {
                continue;
            }
            bool isActive = index < static_cast<int>(m_modeSlots.size()) && m_modeSlots[index] == activeMode;
            float baseScale = MODE_ICON_SIZE / 40.f;
            float targetScale = (activeMode < 0) ? baseScale : (isActive ? baseScale : baseScale * 0.8f);
            int targetOpacity = (activeMode < 0) ? 150 : (isActive ? 255 : 100);
            icon->setScale(targetScale);
            icon->setOpacity(targetOpacity);
        }

        updateHints();
    }

    void AfterflowOverlay::updateHints() {
        if (m_stageHintKeyLabel) { m_stageHintKeyLabel->setVisible(false); }
        if (m_stageHintLabel) { m_stageHintLabel->setVisible(false); }
        if (m_panelHintKeyLabel) { m_panelHintKeyLabel->setVisible(false); }
        if (m_panelHintLabel) { m_panelHintLabel->setVisible(false); }
    }
    void AfterflowOverlay::tickRefresh(float) {
        if (m_isOpen) {
            refresh();
        }
    }

    void AfterflowOverlay::openPanel() {
        if (m_isOpen) {
            return;
        }
        m_isOpen = true;
        syncMini();
        playUiSound("afterflow-ui-open.wav");
        m_logScroll = 0.f;
        m_logViewScroll = 0.f;
        m_logLastCount = 0;
        if (!isMobileHost()) {
            setTouchEnabled(true);
            setMouseEnabled(true);
        }
        if (m_launcher) {
            m_launcher->setVisible(false);
        }
        pauseForPanel();
        layout();
        refresh();
        runAction(CCSequence::create(
            CCDelayTime::create(0.03f),
            CallFuncExt::create([this] {
                if (m_isOpen) {
                    glass::captureBackdrop(this);
                    refresh();
                }
            }),
            nullptr
        ));
        schedule(schedule_selector(AfterflowOverlay::tickRefresh), potatoMode() ? 0.5f : 0.2f);
        schedule(schedule_selector(AfterflowOverlay::animTick));

        m_scrim->stopAllActions();
        m_scrim->setVisible(true);
        m_scrim->setOpacity(0);
        m_scrim->runAction(CCFadeTo::create(0.16f, 150));

        m_deck->stopAllActions();
        m_deck->setVisible(true);
        m_deck->setScale(m_deckScale * 0.88f);
        m_deck->runAction(CCEaseBackOut::create(CCScaleTo::create(0.3f, m_deckScale)));

        if (m_tutorialStep < 0 && !Mod::get()->getSavedValue<bool>(TUTORIAL_DONE_KEY, false)) {
            startTutorial();
        }
    }

    void AfterflowOverlay::closePanel() {
        if (!m_isOpen) {
            return;
        }
        glass::release();
        closeCreditsLayer();
        closeSoundLayer();
        closeLogLayer();
        m_prefCapture.clear();
        closePrefsLayer();
        endTickEdit();
        g_stageKeyCapture = false;
        if (!isMobileHost()) {
            setMouseEnabled(false);
        }
        m_logDragging = false;
        m_logDragMoved = false;
        m_isOpen = false;
        unschedule(schedule_selector(AfterflowOverlay::tickRefresh));
        unschedule(schedule_selector(AfterflowOverlay::animTick));

        m_deck->stopAllActions();
        m_deck->runAction(CCSequence::create(
            CCEaseIn::create(CCScaleTo::create(0.12f, m_deckScale * 0.96f), 1.5f),
            CallFuncExt::create([this] {
                if (!m_isOpen && m_deck) {
                    m_deck->setVisible(false);
                }
            }),
            nullptr
        ));

        m_scrim->stopAllActions();
        m_scrim->runAction(CCSequence::create(
            CCFadeTo::create(0.12f, 0),
            CallFuncExt::create([this] {
                if (!m_isOpen && m_scrim) {
                    m_scrim->setVisible(false);
                }
            }),
            nullptr
        ));

        resumeFromPanel();

        if (isMobileHost()) {
            if (m_launcher) {
                m_launcher->setVisible(showFloatingLauncher() && !miniRequested());
                m_launcher->setScale(m_launcherScale);
            }
        }
        else {
            runAction(CCSequence::create(
                CCDelayTime::create(0.16f),
                CallFuncExt::create([this] {
                    if (!m_isOpen && !isMobileHost()) {
                        setTouchEnabled(false);
                    }
                }),
                nullptr
            ));
        }
        syncMini();
    }

    void AfterflowOverlay::requestOpenPanel() {
        if (m_isOpen || m_openQueued) {
            return;
        }
        m_openQueued = true;
        Ref<AfterflowOverlay> self = this;
        Loader::get()->queueInMainThread([self] {
            self->m_openQueued = false;
            auto* scene = CCScene::get();
            if (!scene || typeinfo_cast<CCTransitionScene*>(scene) || self->getParent() != scene || self->m_isOpen) {
                return;
            }
            self->openPanel();
        });
    }

    void AfterflowOverlay::togglePanel() {
        if (g_stageKeyCapture) {
            cancelStageKeyCapture();
            return;
        }
        if (m_isOpen) {
            closePanel();
        }
        else {
            openPanel();
        }
    }

    void AfterflowOverlay::syncMini() {
        bool const wanted = miniRequested() && !m_isOpen && !inEditor();
        if (m_mini && m_mini->shown() != wanted) {
            m_mini->setShown(wanted);
        }
        if (m_launcher && !m_isOpen) {
            m_launcher->setVisible(showFloatingLauncher() && !miniRequested());
        }
    }

    void AfterflowOverlay::openPrefsFromMini() {
        openPanel();
        if (m_isOpen && m_tutorialStep < 0 && !m_prefsLayer) {
            buildPrefsLayer(1);
        }
    }

    void AfterflowOverlay::popupTick(float) {
        syncMini();
        auto* scene = CCScene::get();
        bool popupOpen = false;
        if (scene) {
            auto* children = scene->getChildren();
            for (unsigned int index = 0; children && index < children->count(); ++index) {
                auto* node = typeinfo_cast<CCNode*>(children->objectAtIndex(index));
                if (node && node != this && node->isVisible() && typeinfo_cast<FLAlertLayer*>(node)) {
                    popupOpen = true;
                    break;
                }
            }
        }
        if (popupOpen == m_popupHidden) {
            return;
        }
        m_popupHidden = popupOpen;
        setVisible(!popupOpen);
        if (!isMobileHost()) {
            setMouseEnabled(!popupOpen && m_isOpen);
        }
    }

    void AfterflowOverlay::onEnter() {
        if (!isMobileHost()) {
            setMouseEnabled(m_isOpen);
        }
        CCLayer::onEnter();
        layout();
        refresh();
        unschedule(schedule_selector(AfterflowOverlay::popupTick));
        schedule(schedule_selector(AfterflowOverlay::popupTick), 0.15f);
        if (m_deck && !m_isOpen) {
            m_deck->setVisible(false);
        }
        if (m_scrim && !m_isOpen) {
            m_scrim->setVisible(false);
        }
        if (m_launcher) {
            m_launcher->setVisible(showFloatingLauncher() && !m_isOpen && !miniRequested());
        }
        unschedule(schedule_selector(AfterflowOverlay::launcherGlassTick));
        if (isMobileHost()) {
            schedule(schedule_selector(AfterflowOverlay::launcherGlassTick), 0.25f);
            launcherGlassTick(0.f);
        }
    }

    void AfterflowOverlay::onExit() {
        if (!isMobileHost()) {
            setMouseEnabled(false);
        }
        g_stageKeyCapture = false;
        m_isOpen = false;
        m_didPauseForPanel = false;
        m_isDraggingLauncher = false;
        m_pressedTarget = HitTarget::None;
        m_pressedNode = nullptr;
        unschedule(schedule_selector(AfterflowOverlay::tickRefresh));
        unschedule(schedule_selector(AfterflowOverlay::animTick));
        unschedule(schedule_selector(AfterflowOverlay::popupTick));
        unschedule(schedule_selector(AfterflowOverlay::launcherGlassTick));
        unschedule(schedule_selector(AfterflowOverlay::launcherHoldTick));
        m_launcherLongPressed = false;
        CCLayer::onExit();
    }

    void AfterflowOverlay::registerWithTouchDispatcher() {
        CCDirector::get()->getTouchDispatcher()->addTargetedDelegate(this, -1000, true);
    }

    bool AfterflowOverlay::handleScrollWheel(float y) {
        if (!m_isOpen || !m_deck || m_tutorialStep >= 0 || m_creditsLayer || m_prefsLayer || m_soundLayer) {
            return false;
        }
        float const steps = std::clamp(y, -3.f, 3.f);
        if (steps == 0.f) {
            return false;
        }
        CCPoint const mouse = geode::cocos::getMousePos();
        CCPoint const deckPoint = m_deck->convertToNodeSpace(mouse);
        bool const overDeck = CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT).containsPoint(deckPoint);
        if (m_logLayer) {
            if (!overDeck || logViewListRect().containsPoint(deckPoint)) {
                m_logViewScroll += steps;
                refresh();
                return true;
            }
            return false;
        }
        if (overDeck && m_activeTab != 0) {
            return false;
        }
        m_logScroll += steps;
        refresh();
        return true;
    }

#ifdef AFTERFLOW_LEGACY_GEODE
    void AfterflowOverlay::scrollWheel(float y, float) {
        handleScrollWheel(y);
    }
#else
    bool AfterflowOverlay::scrollWheel(float y, float) {
        return handleScrollWheel(y);
    }
#endif

    bool AfterflowOverlay::ccTouchBegan(CCTouch* touch, CCEvent*) {
        if (!touch || m_popupHidden) {
            return false;
        }
        if (m_isOpen) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            if (m_tutorialStep >= 0) {
                m_pressedTarget = tutorialHit(deckPoint);
                m_pressedStageSlot = -1;
                return true;
            }
            if (m_soundLayer) {
                m_pressedTarget = HitTarget::None;
                m_pressedStageSlot = -1;
                m_soundDragging = false;
                if (soundBarHitRect().containsPoint(deckPoint)) {
                    m_soundDragging = true;
                    setSoundVolumeFromX(deckPoint.x);
                }
                return true;
            }
            if (m_prefsLayer) {
                m_pressedTarget = HitTarget::None;
                m_pressedStageSlot = -1;
                return true;
            }
            if (m_creditsLayer) {
                m_pressedTarget = HitTarget::None;
                m_pressedStageSlot = -1;
                return true;
            }
            if (m_logLayer) {
                m_pressedTarget = HitTarget::None;
                m_pressedStageSlot = -1;
                m_logViewDragging = false;
                m_logViewDragMoved = false;
                if (logViewListRect().containsPoint(deckPoint)) {
                    m_logViewDragging = true;
                    m_logViewDragStartY = deckPoint.y;
                    m_logViewDragBase = m_logViewScroll;
                }
                return true;
            }
            if (!CCRect(0.f, 0.f, DECK_WIDTH, DECK_HEIGHT).containsPoint(deckPoint)) {
                endTickEdit();
                m_pressedTarget = HitTarget::Outside;
                m_pressedStageSlot = -1;
                return true;
            }
            int stageSlot = -1;
            m_pressedTarget = hitTest(deckPoint, &stageSlot);
            m_pressedStageSlot = stageSlot;
            m_tabDragSlot = -1;
            m_tabDragActive = false;
            if (m_pressedTarget == HitTarget::Tab) {
                m_tabDragSlot = stageSlot;
                m_tabDragStartY = deckPoint.y;
                m_tabDragY = deckPoint.y;
            }
            if (m_pressedTarget != HitTarget::None) {
                glass::pressAt(touch->getLocation());
            }
            if (m_pressedTarget == HitTarget::LogPane) {
                m_logDragging = true;
                m_logDragMoved = false;
                m_logDragStartY = deckPoint.y;
                m_logDragBase = m_logScroll;
            }
            if (m_editingRow >= 0 && !(m_pressedTarget == HitTarget::TickField && stageSlot == m_editingRow)) {
                endTickEdit();
            }
            if (m_pressedTarget == HitTarget::TickSlider) {
                m_draggingSlider = true;
                m_sliderRow = stageSlot;
                m_sliderStartedOver = false;
                if (stageSlot == 2) {
                    m_sliderStartedOver = state.orbBufferTicks > CUSTOM_TICKS_SAFE;
                }
                else if (auto* sliderStage = customStageFor(state.stageIndex)) {
                    int startTicks = stageSlot == 0 ? sliderStage->ticksAll : sliderStage->ticksWave;
                    m_sliderStartedOver = startTicks > CUSTOM_TICKS_SAFE;
                }
                setSliderFromX(deckPoint.x);
                return true;
            }
            if (m_pressedTarget != HitTarget::None) {
                pressTarget(m_pressedTarget);
            }
            return true;
        }

        if (isMobileHost() && m_launcher && m_launcher->isVisible()) {
            CCPoint local = convertTouchToNodeSpace(touch);
            float deltaX = local.x - m_launcherPosition.x;
            float deltaY = local.y - m_launcherPosition.y;
            float const launcherReach = 38.f * m_launcherScale;
            if (deltaX * deltaX + deltaY * deltaY <= launcherReach * launcherReach) {
                m_isDraggingLauncher = true;
                m_launcherMoved = false;
                m_launcherDragStart = local;
                m_launcherDragOffset = CCPoint(m_launcherPosition.x - local.x, m_launcherPosition.y - local.y);
                m_launcher->stopAllActions();
                m_launcher->setScale(m_launcherScale * 1.08f);
                m_launcherLongPressed = false;
                unschedule(schedule_selector(AfterflowOverlay::launcherHoldTick));
                scheduleOnce(schedule_selector(AfterflowOverlay::launcherHoldTick), 0.55f);
                return true;
            }
        }
        return false;
    }

    void AfterflowOverlay::ccTouchMoved(CCTouch* touch, CCEvent*) {
        if (!touch) {
            return;
        }
        if (m_soundLayer) {
            if (m_soundDragging && m_isOpen && m_deck) {
                setSoundVolumeFromX(m_deck->convertToNodeSpace(touch->getLocation()).x);
            }
            return;
        }
        if (m_isDraggingLauncher) {
            CCPoint local = convertTouchToNodeSpace(touch);
            float deltaX = local.x - m_launcherDragStart.x;
            float deltaY = local.y - m_launcherDragStart.y;
            if (deltaX * deltaX + deltaY * deltaY > 64.f) {
                m_launcherMoved = true;
                unschedule(schedule_selector(AfterflowOverlay::launcherHoldTick));
            }
            m_launcherPosition = clampLauncherPosition(CCPoint(local.x + m_launcherDragOffset.x, local.y + m_launcherDragOffset.y));
            m_launcher->setPosition(m_launcherPosition);
            return;
        }

        if (m_logViewDragging && m_logLayer) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            float const travel = m_logViewDragStartY - deckPoint.y;
            if (std::abs(travel) > 6.f) {
                m_logViewDragMoved = true;
            }
            if (m_logViewDragMoved) {
                m_logViewScroll = m_logViewDragBase + travel / LOG_VIEW_LINE_STEP;
                refresh();
            }
            return;
        }

        if (m_tutorialStep >= 0 || m_creditsLayer || m_prefsLayer) {
            return;
        }

        if (m_tabDragSlot >= 0) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            if (!m_tabDragActive && std::abs(deckPoint.y - m_tabDragStartY) > TAB_DRAG_SLOP) {
                m_tabDragActive = true;
                restorePressed();
                glass::release();
                if (m_activeTab != m_tabOrder[m_tabDragSlot]) {
                    m_activeTab = m_tabOrder[m_tabDragSlot];
                    applyTab();
                    refresh();
                }
            }
            if (m_tabDragActive) {
                m_tabDragY = std::clamp(deckPoint.y, tabSlotRect(TAB_COUNT - 1).origin.y, tabSlotRect(0).getMaxY());
                int const targetSlot = tabSlotAtY(m_tabDragY);
                if (targetSlot != m_tabDragSlot) {
                    m_tabDragSlot = targetSlot;
                    m_activeTab = m_tabOrder[targetSlot];
                    applyTab();
                    refresh();
                }
                drawTabIndicator();
            }
            return;
        }

        if (m_draggingSlider) {
            if (m_isOpen) {
                setSliderFromX(m_deck->convertToNodeSpace(touch->getLocation()).x);
            }
            return;
        }

        if (m_logDragging && m_isOpen) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            float const travel = m_logDragStartY - deckPoint.y;
            if (std::abs(travel) > 5.f) {
                m_logDragMoved = true;
            }
            if (m_logDragMoved) {
                m_logScroll = m_logDragBase + travel / LOG_LINE_STEP;
                refresh();
            }
            return;
        }

        if (m_isOpen && m_pressedTarget != HitTarget::None) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            int stageSlot = -1;
            HitTarget target = hitTest(deckPoint, &stageSlot);
            if (target != m_pressedTarget || (target == HitTarget::StageSlot && stageSlot != m_pressedStageSlot)) {
                restorePressed();
                m_pressedTarget = HitTarget::None;
            }
        }
    }

    void AfterflowOverlay::ccTouchEnded(CCTouch* touch, CCEvent*) {
        if (!touch) {
            return;
        }
        if (m_isDraggingLauncher) {
            m_isDraggingLauncher = false;
            unschedule(schedule_selector(AfterflowOverlay::launcherHoldTick));
            if (m_launcher) {
                m_launcher->stopAllActions();
                m_launcher->setScale(m_launcherScale);
            }
            if (m_launcherLongPressed) {
                m_launcherLongPressed = false;
                return;
            }
            if (m_launcherMoved) {
                saveLauncherPosition();
                if (m_launcherGlass && m_launcherGlassLive) {
                    glass::captureBackdrop(this, true);
                }
            }
            else {
                requestOpenPanel();
            }
            return;
        }

        if (m_draggingSlider) {
            int releasedRow = m_sliderRow;
            m_draggingSlider = false;
            m_sliderRow = -1;
            m_pressedTarget = HitTarget::None;
            saveCustomStages();
            if (releasedRow == 2) {
                saveOrbBuffer();
                if (!m_sliderStartedOver && state.orbBufferTicks > CUSTOM_TICKS_SAFE) {
                    showHighTicksPopup();
                }
            }
            if (releasedRow >= 0 && releasedRow <= 1 && !m_sliderStartedOver) {
                if (auto* sliderStage = customStageFor(state.stageIndex)) {
                    int endTicks = releasedRow == 0 ? sliderStage->ticksAll : sliderStage->ticksWave;
                    if (endTicks > CUSTOM_TICKS_SAFE) {
                        showHighTicksPopup();
                    }
                }
            }
            return;
        }

        if (m_tabDragSlot >= 0) {
            bool const dragged = m_tabDragActive;
            float const pillBottom = std::clamp(
                m_tabDragY - TAB_ITEM_H * 0.5f,
                tabSlotRect(TAB_COUNT - 1).origin.y,
                tabSlotRect(0).origin.y
            );
            m_tabDragSlot = -1;
            m_tabDragActive = false;
            if (dragged) {
                m_tabIndY = pillBottom;
                m_pressedTarget = HitTarget::None;
                restorePressed();
                applyTab();
                refresh();
                return;
            }
            layoutTabLabels();
        }

        if (!m_isOpen) {
            restorePressed();
            m_pressedTarget = HitTarget::None;
            return;
        }

        if (m_soundLayer) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            bool const wasDragging = m_soundDragging;
            m_soundDragging = false;
            if (wasDragging) {
                playChosenSound(clickSoundVolume());
                return;
            }
            handleSoundTap(deckPoint);
            return;
        }

        if (m_prefsLayer) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            handlePrefsTap(deckPoint);
            return;
        }

        if (m_creditsLayer) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            if (creditsCloseRect().containsPoint(deckPoint) || !creditsCardRect().containsPoint(deckPoint)) {
                closeCreditsLayer();
            }
            return;
        }

        if (m_logLayer) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            bool const wasDragging = m_logViewDragging;
            bool const moved = m_logViewDragMoved;
            m_logViewDragging = false;
            m_logViewDragMoved = false;
            if (logViewCloseRect().containsPoint(deckPoint) || !logViewCardRect().containsPoint(deckPoint)) {
                closeLogLayer();
            }
            else if (wasDragging && !moved) {
                m_logViewScroll = 0.f;
                refresh();
            }
            return;
        }

        if (m_tutorialStep >= 0) {
            HitTarget pressed = m_pressedTarget;
            m_pressedTarget = HitTarget::None;
            if (pressed == HitTarget::TutorialSkip || pressed == HitTarget::TutorialNext) {
                CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
                if (tutorialHit(deckPoint) == pressed) {
                    playUiSound("afterflow-ui-tap.wav");
                    if (pressed == HitTarget::TutorialSkip) {
                        finishTutorial();
                    }
                    else {
                        advanceTutorial();
                    }
                }
            }
            return;
        }

        if (m_pressedTarget == HitTarget::LogPane) {
            m_pressedTarget = HitTarget::None;
            bool const moved = m_logDragMoved;
            m_logDragging = false;
            m_logDragMoved = false;
            if (!moved) {
                m_logScroll = 0.f;
                refresh();
            }
            return;
        }

        HitTarget target = m_pressedTarget;
        m_pressedTarget = HitTarget::None;
        if (target == HitTarget::Outside) {
            restorePressed();
            closePanel();
            return;
        }
        if (target != HitTarget::None) {
            CCPoint deckPoint = m_deck->convertToNodeSpace(touch->getLocation());
            int stageSlot = -1;
            HitTarget released = hitTest(deckPoint, &stageSlot);
            bool isSameTarget = released == target && (target != HitTarget::StageSlot || stageSlot == m_pressedStageSlot);
            restorePressed();
            if (isSameTarget) {
                performTarget(target);
            }
            return;
        }
        restorePressed();
    }

    void AfterflowOverlay::ccTouchCancelled(CCTouch*, CCEvent*) {
        m_soundDragging = false;
        m_logDragging = false;
        m_logDragMoved = false;
        m_logViewDragging = false;
        m_logViewDragMoved = false;
        if (m_draggingSlider) {
            m_draggingSlider = false;
            m_sliderRow = -1;
            saveCustomStages();
        }
        if (m_isDraggingLauncher) {
            m_isDraggingLauncher = false;
            m_launcherLongPressed = false;
            unschedule(schedule_selector(AfterflowOverlay::launcherHoldTick));
            if (m_launcher) {
                m_launcher->stopAllActions();
                m_launcher->setScale(m_launcherScale);
            }
            if (m_launcherMoved) {
                saveLauncherPosition();
            }
        }
        if (m_tabDragSlot >= 0) {
            bool const dragged = m_tabDragActive;
            m_tabDragSlot = -1;
            m_tabDragActive = false;
            if (dragged) {
                applyTab();
                drawTabIndicator();
            }
            else {
                layoutTabLabels();
            }
        }
        restorePressed();
        m_pressedTarget = HitTarget::None;
    }

    AfterflowOverlay::HitTarget AfterflowOverlay::tutorialHit(CCPoint const& point) const {
        if (m_tutorialStep < 0 || !m_tutCard) {
            return HitTarget::None;
        }
        CCPoint origin = m_tutCard->getPosition();
        bool const isLast = m_tutorialStep >= m_tutTotal - 1;
        if (!isLast && tutorialSkipRect(origin).containsPoint(point)) {
            return HitTarget::TutorialSkip;
        }
        if (tutorialNextRect(origin).containsPoint(point)) {
            return HitTarget::TutorialNext;
        }
        return HitTarget::None;
    }

    void AfterflowOverlay::clearTutorialLayer() {
        if (m_tutorialLayer) {
            m_tutorialLayer->removeFromParentAndCleanup(true);
        }
        m_tutorialLayer = nullptr;
        m_tutShade = nullptr;
        m_tutFx = nullptr;
        m_tutCursor = nullptr;
        m_tutProgress = nullptr;
        m_tutCard = nullptr;
        m_tutClosing = false;
    }

    void AfterflowOverlay::startTutorial() {
        endTickEdit();
        m_draggingSlider = false;
        clearTutorialLayer();
        m_tutorialStep = 0;
        showTutorialStep();
    }

    void AfterflowOverlay::showTutorialStep() {
        auto steps = tutorialSteps();
        if (m_tutorialStep < 0 || m_tutorialStep >= static_cast<int>(steps.size())) {
            return;
        }
        auto const& step = steps[m_tutorialStep];
        int tab = step.tab;
        int const wantPage = step.focus == TF_SIMPLEBOX ? 1 : (step.focus == TF_FPSBOX ? 0 : m_fpsPage);
        bool const pageChanged = wantPage != m_fpsPage;
        m_fpsPage = wantPage;
        if (tab >= 0 && tab < TAB_COUNT && tab != m_activeTab) {
            m_activeTab = tab;
            applyTab();
            refresh();
        }
        else if (pageChanged) {
            refresh();
        }
        buildTutorialLayer();
        beginTutorialMotion(step);
    }

    void AfterflowOverlay::advanceTutorial() {
        if (m_tutTapNow && !m_tutActionDone) {
            int pendingTab = tutorialTabFor(m_tutKindNow);
            if (pendingTab >= 0 && pendingTab < TAB_COUNT && pendingTab != m_activeTab) {
                m_activeTab = pendingTab;
                applyTab();
                refresh();
            }
        }
        ++m_tutorialStep;
        if (m_tutorialStep >= static_cast<int>(tutorialSteps().size())) {
            finishTutorial();
            return;
        }
        showTutorialStep();
    }

    void AfterflowOverlay::finishTutorial() {
        m_tutorialStep = -1;
        Mod::get()->setSavedValue<bool>(TUTORIAL_DONE_KEY, true);
        (void)Mod::get()->saveData();
        if (m_tutorialLayer) {
            m_tutClosing = true;
            m_tutKindNow = -1;
            m_tutKind2 = -1;
            m_tutCardTarget = CCPoint(m_tutCardTarget.x, -m_tutCardH - 40.f);
            m_tutSpotTarget = CCRect(-40.f, -40.f, DECK_WIDTH + 80.f, DECK_HEIGHT + 80.f);
        }
    }

    void AfterflowOverlay::buildTutorialLayer() {
        auto steps = tutorialSteps();
        if (!m_deck || m_tutorialStep < 0 || m_tutorialStep >= static_cast<int>(steps.size())) {
            return;
        }
        auto const& step = steps[m_tutorialStep];
        bool const isFirst = m_tutorialStep == 0;
        bool const isLast = m_tutorialStep == static_cast<int>(steps.size()) - 1;
        m_tutTotal = static_cast<int>(steps.size());
        float const cardHeight = tutorialCardHeight(step.lines.size());
        m_tutCardH = cardHeight;
        ccColor4F const clear = color4(0, 0, 0, 0);

        if (!m_tutorialLayer) {
            m_tutorialLayer = CCNode::create();
            m_tutorialLayer->setContentSize(CCSize(DECK_WIDTH, DECK_HEIGHT));
            m_deck->addChild(m_tutorialLayer, 30);

            m_tutShade = makeDrawNode();
            m_tutorialLayer->addChild(m_tutShade, 0);

            m_tutCard = CCNode::create();
            m_tutorialLayer->addChild(m_tutCard, 3);
            m_tutCard->setPosition(CCPoint((DECK_WIDTH - TUTORIAL_CARD_W) * 0.5f, -cardHeight - 30.f));

            m_tutFx = makeDrawNode();
            m_tutorialLayer->addChild(m_tutFx, 4);

            m_tutCursor = makeDrawNode();
            ccColor4F shadow = color4(0, 0, 0, 90);
            CCPoint headShadow[3] = { CCPoint(2.f, -2.f), CCPoint(2.f, -21.f), CCPoint(15.f, -15.f) };
            m_tutCursor->drawPolygon(headShadow, 3, shadow, 0.f, clear);
            CCPoint head[3] = { CCPoint(0.f, 0.f), CCPoint(0.f, -19.f), CCPoint(13.f, -13.f) };
            m_tutCursor->drawPolygon(head, 3, color4(250, 251, 255, 255), 0.f, clear);
            CCPoint tail[4] = { CCPoint(3.5f, -13.5f), CCPoint(7.5f, -21.5f), CCPoint(11.f, -20.f), CCPoint(8.f, -12.5f) };
            m_tutCursor->drawPolygon(tail, 4, color4(250, 251, 255, 255), 0.f, clear);
            ccColor4F edge = color4(14, 15, 22, 255);
            m_tutCursor->drawSegment(CCPoint(0.f, 0.f), CCPoint(0.f, -19.f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(0.f, -19.f), CCPoint(4.f, -14.6f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(4.f, -14.6f), CCPoint(7.5f, -21.5f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(7.5f, -21.5f), CCPoint(11.f, -20.f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(11.f, -20.f), CCPoint(8.f, -12.8f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(8.f, -12.8f), CCPoint(13.f, -13.f), 0.7f, edge);
            m_tutCursor->drawSegment(CCPoint(13.f, -13.f), CCPoint(0.f, 0.f), 0.7f, edge);
            m_tutCursor->setScale(0.f);
            m_tutCursor->setVisible(false);
            m_tutorialLayer->addChild(m_tutCursor, 5);

            m_tutAlpha = 0.f;
            m_tutClosing = false;
            m_tutTime = 0.f;
            m_tutSpot = CCRect(-40.f, -40.f, DECK_WIDTH + 80.f, DECK_HEIGHT + 80.f);
            m_tutSpotTarget = m_tutSpot;
            m_tutCursorPos = CCPoint(DECK_WIDTH * 0.5f, 140.f);
            m_tutCursor->setPosition(m_tutCursorPos);
            m_tutCursorVis = 0.f;
            m_tutProgShown = 0.f;
            m_tutRippleT = -1.f;
            m_tutKindNow = -1;
            m_tutKind2 = -1;
        }

        m_tutProgress = nullptr;
        m_tutCard->removeAllChildrenWithCleanup(true);
        m_tutCard->setContentSize(CCSize(TUTORIAL_CARD_W, cardHeight));

        auto* glow = makeDrawNode();
        drawCurvedRect(glow, CCRect(-4.f, -4.f, TUTORIAL_CARD_W + 8.f, cardHeight + 8.f), 15.f, clear, color4(accentColor(), 34), 2.f);
        m_tutCard->addChild(glow, 0);
        auto* bg = makeDrawNode();
        drawCurvedRect(bg, CCRect(0.f, 0.f, TUTORIAL_CARD_W, cardHeight), 12.f, color4(getUISurfaceColor(), 250), color4(accentColor(), 150), 1.5f);
        m_tutCard->addChild(bg, 1);

        m_tutProgress = makeDrawNode();
        m_tutCard->addChild(m_tutProgress, 2);

        auto popIn = [](CCNode* node, float delay, float dx, float dy) {
            node->runAction(CCSequence::create(
                CCDelayTime::create(delay),
                CCSpawn::create(
                    CCFadeIn::create(0.24f),
                    CCEaseOut::create(CCMoveBy::create(0.24f, CCPoint(dx, dy)), 2.f),
                    nullptr
                ),
                nullptr
            ));
        };

        if (auto* title = makeLabel(step.title, true, 0.82f, onSurfaceStrong())) {
            title->setAnchorPoint(CCPoint(0.f, 0.5f));
            title->setPosition(CCPoint(26.f - 14.f, cardHeight - 50.f));
            fitLabelToWidth(title, TUTORIAL_CARD_W - 130.f);
            title->setOpacity(0);
            m_tutCard->addChild(title, 3);
            popIn(title, 0.05f, 14.f, 0.f);
        }
        if (auto* counter = makeLabel(fmt::format("{}/{}", m_tutorialStep + 1, steps.size()), false, 0.58f, faintTextColor())) {
            counter->setAnchorPoint(CCPoint(1.f, 0.5f));
            counter->setPosition(CCPoint(TUTORIAL_CARD_W - 24.f, cardHeight - 22.f));
            m_tutCard->addChild(counter, 3);
        }
        float lineY = cardHeight - 76.f;
        float delay = 0.12f;
        for (auto const& line : step.lines) {
            if (auto* label = makeLabel(line, false, 0.6f, softTextColor())) {
                label->setAnchorPoint(CCPoint(0.f, 0.5f));
                label->setPosition(CCPoint(26.f, lineY - 8.f));
                fitLabelToWidth(label, TUTORIAL_CARD_W - 52.f);
                label->setOpacity(0);
                m_tutCard->addChild(label, 3);
                popIn(label, delay, 0.f, 8.f);
            }
            lineY -= 22.f;
            delay += 0.06f;
        }

        CCPoint const zero(0.f, 0.f);
        if (!isLast) {
            makeDeckButton(m_tutCard, tutorialSkipRect(zero), "skip", false, false, 0.62f);
        }
        makeDeckButton(m_tutCard, tutorialNextRect(zero), isLast ? "done" : (isFirst ? "go" : "next"), true, false, 0.62f);
    }

    void AfterflowOverlay::beginTutorialMotion(TutorialStep const& step) {
        if (!m_tutorialLayer) {
            return;
        }
        m_tutKindNow = step.cursor;
        m_tutTapNow = step.tap;
        m_tutFocusNow = step.focus;
        m_tutKind2 = step.cursor2;
        m_tutPhase = 0;
        m_tutPhaseTime = 0.f;
        m_tutActionDone = false;

        std::vector<CCRect> avoid;
        for (int kind : { step.cursor, step.focus, step.cursor2 }) {
            if (kind >= 0) {
                avoid.push_back(tutorialRectFor(kind, m_tabOrder));
            }
        }
        m_tutCardTarget = tutorialPickCardOrigin(m_tutCardH, avoid, step.cursor < 0);

        if (step.cursor >= 0) {
            m_tutSpotTarget = tutorialRectFor(step.cursor, m_tabOrder);
        }
        else {
            m_tutSpotTarget = tutorialRectFor(step.focus, m_tabOrder);
            m_tutPhase = 2;
        }
    }

    void AfterflowOverlay::tutorialFrame(float dt) {
        if (!m_tutorialLayer || !m_tutShade || !m_tutCard || !m_tutCursor || !m_tutFx) {
            return;
        }
        dt = std::min(dt, 0.05f);
        m_tutTime += dt;
        auto ease = [dt](float current, float target, float rate) {
            return current + (target - current) * (1.f - std::exp(-rate * dt));
        };

        if (m_tutClosing) {
            m_tutAlpha -= dt * 3.2f;
            if (m_tutAlpha <= 0.f) {
                clearTutorialLayer();
                return;
            }
        }
        else if (m_tutAlpha < 1.f) {
            m_tutAlpha = std::min(1.f, m_tutAlpha + dt * 4.f);
        }

        float pressScale = 1.f;
        if (m_tutKindNow >= 0) {
            CCRect targetRect = tutorialRectFor(m_tutKindNow, m_tabOrder);
            CCPoint goal(targetRect.getMidX(), targetRect.getMidY());
            if (m_tutPhase == 0) {
                float dx = goal.x - m_tutCursorPos.x;
                float dy = goal.y - m_tutCursorPos.y;
                float dist = std::sqrt(dx * dx + dy * dy);
                if (dist < 2.5f) {
                    m_tutCursorPos = goal;
                    m_tutPhaseTime = 0.f;
                    if (m_tutTapNow) {
                        m_tutPhase = 1;
                        m_tutActionDone = false;
                    }
                    else {
                        m_tutPhase = 2;
                        m_tutSpotTarget = tutorialRectFor(m_tutFocusNow, m_tabOrder);
                    }
                }
                else {
                    float stepLen = std::max(dist * (1.f - std::exp(-6.5f * dt)), 160.f * dt);
                    stepLen = std::min(stepLen, dist);
                    m_tutCursorPos.x += dx / dist * stepLen;
                    m_tutCursorPos.y += dy / dist * stepLen;
                }
            }
            else if (m_tutPhase == 1) {
                m_tutPhaseTime += dt;
                float t = std::clamp(m_tutPhaseTime / 0.3f, 0.f, 1.f);
                pressScale = 1.f - 0.2f * std::sin(3.14159265f * t);
                if (!m_tutActionDone && m_tutPhaseTime >= 0.13f) {
                    m_tutActionDone = true;
                    m_tutRippleT = 0.f;
                    int tab = tutorialTabFor(m_tutKindNow);
                    if (tab >= 0 && tab < TAB_COUNT && tab != m_activeTab) {
                        m_activeTab = tab;
                        applyTab();
                        refresh();
                    }
                    m_tutSpotTarget = tutorialRectFor(m_tutFocusNow, m_tabOrder);
                }
                if (m_tutPhaseTime >= 0.34f) {
                    m_tutPhase = 2;
                    m_tutPhaseTime = 0.f;
                }
            }
            else {
                m_tutPhaseTime += dt;
                if (m_tutKind2 >= 0 && m_tutPhaseTime >= 1.6f) {
                    m_tutKindNow = m_tutKind2;
                    m_tutKind2 = -1;
                    m_tutTapNow = false;
                    m_tutFocusNow = m_tutKindNow;
                    m_tutSpotTarget = tutorialRectFor(m_tutKindNow, m_tabOrder);
                    m_tutPhase = 0;
                }
            }
        }
        m_tutCursorVis = ease(m_tutCursorVis, m_tutKindNow >= 0 ? 1.f : 0.f, 10.f);
        float bob = (m_tutPhase == 2 && m_tutKindNow >= 0) ? std::sin(m_tutTime * 3.f) * 1.6f : 0.f;
        m_tutCursor->setPosition(CCPoint(m_tutCursorPos.x, m_tutCursorPos.y + bob));
        m_tutCursor->setScale(1.3f * m_tutCursorVis * pressScale);
        m_tutCursor->setVisible(m_tutCursorVis > 0.03f);

        glass::clear(m_tutFx);
        if (m_tutRippleT >= 0.f) {
            m_tutRippleT += dt;
            float t = m_tutRippleT / 0.55f;
            if (t >= 1.f) {
                m_tutRippleT = -1.f;
            }
            else {
                float fade = 1.f - t;
                for (int ring = 0; ring < 2; ++ring) {
                    float ringT = std::clamp(t - 0.18f * static_cast<float>(ring), 0.f, 1.f);
                    if (ringT <= 0.f) {
                        continue;
                    }
                    float radius = 5.f + 30.f * (1.f - (1.f - ringT) * (1.f - ringT));
                    m_tutFx->drawCircle(
                        m_tutCursorPos, radius, color4(0, 0, 0, 0), 2.f,
                        color4(accentColor(), static_cast<int>(200.f * fade * (ring == 0 ? 1.f : 0.6f))), 32
                    );
                }
            }
        }

        m_tutSpot.origin.x = ease(m_tutSpot.origin.x, m_tutSpotTarget.origin.x, 9.f);
        m_tutSpot.origin.y = ease(m_tutSpot.origin.y, m_tutSpotTarget.origin.y, 9.f);
        m_tutSpot.size.width = ease(m_tutSpot.size.width, m_tutSpotTarget.size.width, 9.f);
        m_tutSpot.size.height = ease(m_tutSpot.size.height, m_tutSpotTarget.size.height, 9.f);

        glass::clear(m_tutShade);
        CCRect lit = padRect(m_tutSpot, 7.f);
        float x0 = std::clamp(lit.getMinX(), 0.f, DECK_WIDTH);
        float x1 = std::clamp(lit.getMaxX(), 0.f, DECK_WIDTH);
        float y0 = std::clamp(lit.getMinY(), 0.f, DECK_HEIGHT);
        float y1 = std::clamp(lit.getMaxY(), 0.f, DECK_HEIGHT);
        ccColor4F shadeColor = color4(0, 0, 0, static_cast<int>(168.f * std::clamp(m_tutAlpha, 0.f, 1.f)));
        ccColor4F clearColor = color4(0, 0, 0, 0);
        auto fillBlock = [&](float ax, float ay, float bx, float by) {
            if (bx - ax < 0.5f || by - ay < 0.5f) {
                return;
            }
            CCPoint points[4] = { CCPoint(ax, ay), CCPoint(bx, ay), CCPoint(bx, by), CCPoint(ax, by) };
            m_tutShade->drawPolygon(points, 4, shadeColor, 0.f, clearColor);
        };
        fillBlock(0.f, 0.f, DECK_WIDTH, y0);
        fillBlock(0.f, y1, DECK_WIDTH, DECK_HEIGHT);
        fillBlock(0.f, y0, x0, y1);
        fillBlock(x1, y0, DECK_WIDTH, y1);

        float pulse = 0.5f + 0.5f * std::sin(m_tutTime * 3.4f);
        float alpha = std::clamp(m_tutAlpha, 0.f, 1.f);
        for (int ring = 3; ring >= 1; --ring) {
            float spread = 2.5f * static_cast<float>(ring) + 1.5f * pulse;
            drawCurvedRect(
                m_tutShade, padRect(lit, spread), 9.f + spread, clearColor,
                color4(accentColor(), static_cast<int>(48.f / static_cast<float>(ring) * alpha)), 1.5f
            );
        }
        drawCurvedRect(m_tutShade, lit, 9.f, clearColor, color4(accentColor(), static_cast<int>((150.f + 90.f * pulse) * alpha)), 2.f);

        CCPoint cardPos = m_tutCard->getPosition();
        m_tutCard->setPosition(CCPoint(
            ease(cardPos.x, m_tutCardTarget.x, 10.f),
            ease(cardPos.y, m_tutCardTarget.y, 10.f)
        ));

        if (m_tutProgress) {
            m_tutProgShown = ease(m_tutProgShown, static_cast<float>(std::max(m_tutorialStep, 0)), 9.f);
            glass::clear(m_tutProgress);
            float x = 26.f;
            float y = m_tutCardH - 22.f;
            for (int index = 0; index < m_tutTotal; ++index) {
                float nearness = std::clamp(1.f - std::abs(static_cast<float>(index) - m_tutProgShown), 0.f, 1.f);
                float width = 10.f + 22.f * nearness;
                bool reached = static_cast<float>(index) <= m_tutProgShown + 0.5f;
                drawCurvedRect(
                    m_tutProgress, CCRect(x, y - 2.5f, width, 5.f), 2.5f,
                    reached ? color4(accentColor(), 235) : panelTint(40),
                    color4(0, 0, 0, 0), 0.f
                );
                x += width + 5.f;
            }
        }
    }

    int AfterflowOverlay::tabSlotOfId(int id) const {
        for (int slot = 0; slot < TAB_COUNT; ++slot) {
            if (m_tabOrder[slot] == id) {
                return slot;
            }
        }
        return 0;
    }

    int AfterflowOverlay::tabSlotAtY(float y) const {
        float const rel = (TAB_TOP - y) / TAB_PITCH;
        return std::clamp(static_cast<int>(std::floor(rel)), 0, TAB_COUNT - 1);
    }

    void AfterflowOverlay::layoutTabLabels() {
        int const activeSlot = tabSlotOfId(m_activeTab);
        for (int slot = 0; slot < TAB_COUNT; ++slot) {
            auto* label = m_tabLabels[slot];
            if (!label) {
                continue;
            }
            char const* name = tabName(m_tabOrder[slot]);
            char const* shown = label->getString();
            if (!shown || std::string(shown) != loc(name)) {
                locSet(label, name);
            }
            bool const isActive = slot == activeSlot;
            label->stopAllActions();
            label->setPosition(CCPoint(tabSlotRect(slot).getMidX(), tabSlotRect(slot).getMidY()));
            label->setColor(isActive ? accentColor() : faintTextColor());
            label->setOpacity(isActive ? 255 : 185);
            label->setScale(TAB_LABEL_SCALE * getUIFontScale());
            fitLabelToWidth(label, TAB_ITEM_W - 12.f);
        }
    }

    void AfterflowOverlay::drawTabIndicator() {
        if (!m_tabBar) {
            return;
        }
        glass::clear(m_tabBar);
        auto drawPill = [this](float bottom, float height) {
            drawCurvedRect(
                m_tabBar,
                CCRect(TAB_ITEM_X, bottom, TAB_ITEM_W, height),
                10.f,
                color4(accentColor(), 38),
                color4(accentColor(), 112),
                1.2f
            );
        };
        float const lowest = tabSlotRect(TAB_COUNT - 1).origin.y;
        float const highest = tabSlotRect(0).origin.y;
        if (m_tabDragActive) {
            float bottom = std::clamp(m_tabDragY - TAB_ITEM_H * 0.5f, lowest, highest);
            drawPill(bottom, TAB_ITEM_H);
            return;
        }
        float travel = m_tabIndTarget - m_tabIndY;
        float stretch = std::min(std::abs(travel) * 0.2f, 20.f);
        float y = travel >= 0.f ? m_tabIndY : m_tabIndY - stretch;
        drawPill(y, TAB_ITEM_H + stretch);
    }

    void AfterflowOverlay::animTick(float dt) {
        if (!m_isOpen) {
            return;
        }
        dt = std::min(dt, 0.05f);

        if (getUIGlass()) {
            glass::step(std::min(dt, 1.f / 60.f));
            if (!isMobileHost() && m_deck) {
                glass::steerLight(
                    geode::cocos::getMousePos(),
                    m_deck->convertToWorldSpace(CCPoint(DECK_WIDTH * 0.5f, DECK_HEIGHT * 0.5f)),
                    dt
                );
            }
            if (auto* manager = GameManager::get(); manager && !manager->m_playLayer) {
                glass::g_liveTimer += dt;
                float const backdropInterval = isMobileHost() ? (1.f / 8.f) : (1.f / 15.f);
                if (glass::g_liveTimer >= backdropInterval) {
                    glass::g_liveTimer = 0.f;
                    glass::captureBackdrop(this);
                }
            }
        }

        if (m_tabIndY >= 0.f && std::abs(m_tabIndTarget - m_tabIndY) > 0.05f) {
            m_tabIndY += (m_tabIndTarget - m_tabIndY) * (1.f - std::exp(-16.f * dt));
            if (std::abs(m_tabIndTarget - m_tabIndY) < 0.3f) {
                m_tabIndY = m_tabIndTarget;
            }
            drawTabIndicator();
        }

        bool barsMoving = false;
        for (int index = 0; index < 3; ++index) {
            if (m_barShown[index] < 0.f) {
                continue;
            }
            float diff = m_barTarget[index] - m_barShown[index];
            if (std::abs(diff) > 0.05f) {
                m_barShown[index] += diff * (1.f - std::exp(-14.f * dt));
                if (std::abs(m_barTarget[index] - m_barShown[index]) < 0.08f) {
                    m_barShown[index] = m_barTarget[index];
                }
                barsMoving = true;
            }
        }
        if (barsMoving && m_activeTab == 1 && !m_draggingSlider) {
            refresh();
        }

        tutorialFrame(dt);
    }

    void AfterflowOverlay::beginTickEdit(int row) {
        if (row < 0 || row > 2 || !m_tickInputs[row] || (row < 2 && !customStageFor(state.stageIndex))) {
            return;
        }
        m_editingRow = row;
        m_suppressTickInput = true;
        locSet(m_tickInputs[row], "");
        m_suppressTickInput = false;
        m_tickInputs[row]->focus();
    }

    void AfterflowOverlay::endTickEdit() {
        if (m_editingRow >= 0 && m_editingRow < 3 && m_tickInputs[m_editingRow]) {
#ifdef AFTERFLOW_LEGACY_GEODE
            m_tickInputs[m_editingRow]->defocus();
#else
            m_tickInputs[m_editingRow]->unfocus();
#endif
        }
        m_editingRow = -1;
    }

    void AfterflowOverlay::onTickInput(int row, std::string const& text) {
        if (m_suppressTickInput || row < 0 || row > 2) {
            return;
        }
        if (row == 2) {
            if (text.empty()) {
                return;
            }
            if (m_editingRow < 0) {
                m_editingRow = row;
            }
            int const orbRaw = std::atoi(text.c_str());
            int const orbValue = std::clamp(orbRaw, 0, ORB_BUFFER_MAX);
            if (orbRaw > ORB_BUFFER_MAX && m_tickInputs[row]) {
                m_suppressTickInput = true;
                locSet(m_tickInputs[row], fmt::format("{}", orbValue));
                m_suppressTickInput = false;
            }
            if (state.orbBufferTicks == orbValue) {
                return;
            }
            bool const orbCrossedSafe = state.orbBufferTicks <= CUSTOM_TICKS_SAFE && orbValue > CUSTOM_TICKS_SAFE;
            setOrbBufferTicks(orbValue);
            refresh();
            if (orbCrossedSafe) {
                endTickEdit();
                showHighTicksPopup();
            }
            return;
        }
        auto* custom = customStageFor(state.stageIndex);
        if (!custom || text.empty()) {
            return;
        }
        if (m_editingRow < 0) {
            m_editingRow = row;
        }
        int raw = std::atoi(text.c_str());
        int value = clampCustomTicks(raw);
        if (raw > CUSTOM_TICKS_MAX && m_tickInputs[row]) {
            m_suppressTickInput = true;
            locSet(m_tickInputs[row], fmt::format("{}", value));
            m_suppressTickInput = false;
        }
        int& ticks = row == 0 ? custom->ticksAll : custom->ticksWave;
        if (ticks == value) {
            return;
        }
        bool const crossedSafe = ticks <= CUSTOM_TICKS_SAFE && value > CUSTOM_TICKS_SAFE;
        ticks = value;
        saveCustomStages();
        setStageIndex(state.stageIndex);
        if (crossedSafe) {
            endTickEdit();
            showHighTicksPopup();
        }
    }

    void AfterflowOverlay::setSliderFromX(float x) {
        if (m_sliderRow == 2) {
            float const orbRatio = std::clamp((x - STAGE_BAR_X) / STAGE_BAR_WIDTH, 0.f, 1.f);
            int const orbValue = std::clamp(static_cast<int>(std::lround(orbRatio * static_cast<float>(ORB_BUFFER_MAX))), 0, ORB_BUFFER_MAX);
            if (orbValue != state.orbBufferTicks) {
                state.orbBufferTicks = orbValue;
                rearmAssist();
                refresh();
            }
            return;
        }
        auto* custom = customStageFor(state.stageIndex);
        if (!custom || m_sliderRow < 0 || m_sliderRow > 1) {
            return;
        }
        float ratio = std::clamp((x - STAGE_BAR_X) / STAGE_BAR_WIDTH, 0.f, 1.f);
        int value = clampCustomTicks(static_cast<int>(std::lround(
            static_cast<float>(CUSTOM_TICKS_MIN) + ratio * static_cast<float>(CUSTOM_TICKS_MAX - CUSTOM_TICKS_MIN)
        )));
        int& ticks = m_sliderRow == 0 ? custom->ticksAll : custom->ticksWave;
        if (ticks == value) {
            return;
        }
        ticks = value;
        setStageIndex(state.stageIndex);
    }

    AfterflowOverlay::HitTarget AfterflowOverlay::hitTest(CCPoint const& point, int* stageSlot) const {
        if (logoRect().containsPoint(point)) {
            return HitTarget::Logo;
        }
        for (int tabIndex = 0; tabIndex < TAB_COUNT; ++tabIndex) {
            if (tabSlotRect(tabIndex).containsPoint(point)) {
                if (stageSlot) { *stageSlot = tabIndex; }
                return HitTarget::Tab;
            }
        }
        if (m_activeTab == 4) {
            for (int index = 0; index < SPAM_CHIP_COUNT; ++index) {
                if (spamChipRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::SpamChip;
                }
            }
            for (int index = 0; index < SPAM_STEP_COUNT; ++index) {
                for (int which = 0; which < 2; ++which) {
                    if (spamStepBtnRect(index, which == 1).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = index * 2 + which; }
                        return HitTarget::SpamStep;
                    }
                }
            }
            for (int index = 0; index < SM_COUNT; ++index) {
                for (int which = 0; which < 2; ++which) {
                    if (spamTileBtnRect(index, which == 1).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = index * 2 + which; }
                        return HitTarget::SpamTileStep;
                    }
                }
                if (spamTileRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::SpamTile;
                }
            }
        }
        if (m_activeTab == 5) {
            for (int index = 0; index < 2; ++index) {
                if (fpsSwitchRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::FpsPage;
                }
            }
        }
        if (m_activeTab == 5 && m_fpsPage == 1) {
            if (simpleMasterRect().containsPoint(point)) {
                if (stageSlot) { *stageSlot = 0; }
                return HitTarget::SimpleMaster;
            }
            for (int which = 0; which < 2; ++which) {
                if (simpleBulkRect(which).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = which; }
                    return HitTarget::SimpleBulk;
                }
            }
            for (int index = 0; index < SIMPLE_OPT_COUNT; ++index) {
                if (simpleOptRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::SimpleOpt;
                }
            }
        }
        if (m_activeTab == 5 && m_fpsPage == 0) {
            for (int index = 0; index < FPS_CHIP_COUNT; ++index) {
                if (fpsChipRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::FpsChip;
                }
            }
            for (int which = 0; which < 2; ++which) {
                if (fpsResBtnRect(which == 1).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = which; }
                    return HitTarget::FpsRes;
                }
            }
            for (int index = 0; index < FPS_PRESET_COUNT; ++index) {
                if (fpsPresetRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::FpsPreset;
                }
            }
        }
        if (m_activeTab == 3) {
            for (int index = 0; index < MODE_TICK_COUNT; ++index) {
                for (int which = 0; which < 4; ++which) {
                    if (modeTickStepRect(index, which).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = index * 4 + which; }
                        return HitTarget::ModeTick;
                    }
                }
                if (modeTickCellRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::ModeTickReset;
                }
            }
            if (modeTicksAutoRect().containsPoint(point)) {
                return HitTarget::ModeTicksAuto;
            }
        }
        if (m_activeTab == 2 && creditsRect().containsPoint(point)) {
            return HitTarget::Credits;
        }
        if (m_activeTab == 2 && m_floatToggleButton && floatToggleRect().containsPoint(point)) {
            return HitTarget::FloatToggle;
        }
        if (m_activeTab == 2 && m_floatLookButton && floatLookRect().containsPoint(point)) {
            return HitTarget::FloatLook;
        }
        if (m_activeTab == 2 && m_clickSoundButton && clickSoundRect().containsPoint(point)) {
            return HitTarget::ClickSoundToggle;
        }
        if (m_activeTab == 2 && m_soundLibraryButton && soundLibraryRect().containsPoint(point)) {
            return HitTarget::SoundLibrary;
        }
        if (m_activeTab == 2) {
            for (int index = 0; index < THEME_COUNT; ++index) {
                if (swatchRect(index).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = index; }
                    return HitTarget::Theme;
                }
            }
            for (int cell = 1; cell < SETTINGS_STEP_CELL_COUNT; ++cell) {
                for (int which = 0; which < 2; ++which) {
                    if (settingsStepRect(cell, which == 1).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = (cell - 1) * 2 + which; }
                        return HitTarget::SettingsStep;
                    }
                }
            }
            for (int cell = 0; cell < SETTINGS_CELL_COUNT; ++cell) {
                if (settingsCellRect(cell).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = cell; }
                    return HitTarget::SettingsRow;
                }
            }
        }
        if (m_activeTab == 2) {
            if (configButtonRect(0).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 0; }
                return HitTarget::ImportConfig;
            }
            if (configButtonRect(1).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 1; }
                return HitTarget::ExportConfig;
            }
            if (configButtonRect(2).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 2; }
                return HitTarget::ReplayTutorial;
            }
            if (configButtonRect(3).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 3; }
                return HitTarget::CopyDiagnostics;
            }
        }
        if (CCRect(HELP_X, HELP_Y, HELP_W, DISMISS_HEIGHT).containsPoint(point)) {
            return HitTarget::Help;
        }
        if (langButtonRect().containsPoint(point)) {
            return HitTarget::Lang;
        }
        if (miniButtonRect().containsPoint(point)) {
            return HitTarget::Mini;
        }
        if (prefsButtonRect().containsPoint(point)) {
            return HitTarget::Prefs;
        }
        if (CCRect(DISMISS_X, DISMISS_Y, DISMISS_WIDTH, DISMISS_HEIGHT).containsPoint(point)) {
            return HitTarget::Dismiss;
        }
        if (m_activeTab == 0 && safeModeRect().containsPoint(point)) {
            return HitTarget::SafeMode;
        }
        if (m_activeTab == 0 && logExpandRect().containsPoint(point)) {
            return HitTarget::LogExpand;
        }
        if (m_activeTab == 0 && CCRect(COPY_X, COPY_Y, COPY_WIDTH, COPY_HEIGHT).containsPoint(point)) {
            return HitTarget::CopyLog;
        }
        if (m_activeTab == 0 && logPaneRect().containsPoint(point)) {
            return HitTarget::LogPane;
        }
        if (m_activeTab == 1) {
            for (int index = 0; index < stageTotalCount(); ++index) {
                if (stageSlotRect(index).containsPoint(point)) {
                    if (stageSlot) {
                        *stageSlot = index;
                    }
                    return HitTarget::StageSlot;
                }
            }
        }
        if (m_activeTab == 2 && creditsRect().containsPoint(point)) {
            return HitTarget::Credits;
        }
        if (m_activeTab == 2 && m_floatToggleButton && floatToggleRect().containsPoint(point)) {
            return HitTarget::FloatToggle;
        }
        if (m_activeTab == 2 && m_floatLookButton && floatLookRect().containsPoint(point)) {
            return HitTarget::FloatLook;
        }
        if (m_activeTab == 2 && m_clickSoundButton && clickSoundRect().containsPoint(point)) {
            return HitTarget::ClickSoundToggle;
        }
        if (m_activeTab == 2 && m_soundLibraryButton && soundLibraryRect().containsPoint(point)) {
            return HitTarget::SoundLibrary;
        }
        if (m_activeTab == 1) {
            if (orbToggleHitRect().containsPoint(point)) {
                return HitTarget::OrbToggle;
            }
            if (tickValueRect(2).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 2; }
                return HitTarget::TickField;
            }
            if (tickSliderRect(2).containsPoint(point)) {
                if (stageSlot) { *stageSlot = 2; }
                return HitTarget::TickSlider;
            }
            for (int which = 0; which < 4; ++which) {
                if (tickButtonRect(2, which).containsPoint(point)) {
                    if (stageSlot) { *stageSlot = 2 * 4 + which; }
                    return HitTarget::TickAdjust;
                }
            }
            if (!isMobileHost() && stageKeyRect().containsPoint(point)) {
                return HitTarget::StageKey;
            }
            if (customAddRect().containsPoint(point)) {
                return HitTarget::StageAdd;
            }
            if (customStageFor(state.stageIndex)) {
                if (customRemoveRect().containsPoint(point)) {
                    return HitTarget::CustomRemove;
                }
                for (int row = 0; row < 2; ++row) {
                    if (tickValueRect(row).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = row; }
                        return HitTarget::TickField;
                    }
                }
                for (int row = 0; row < 2; ++row) {
                    if (tickSliderRect(row).containsPoint(point)) {
                        if (stageSlot) { *stageSlot = row; }
                        return HitTarget::TickSlider;
                    }
                }
                for (int row = 0; row < 2; ++row) {
                    for (int which = 0; which < 4; ++which) {
                        if (tickButtonRect(row, which).containsPoint(point)) {
                            if (stageSlot) { *stageSlot = row * 4 + which; }
                            return HitTarget::TickAdjust;
                        }
                    }
                }
            }
        }
        return HitTarget::None;
    }

    CCNode* AfterflowOverlay::nodeForTarget(HitTarget target) const {
        switch (target) {
            case HitTarget::Dismiss: return m_dismissButton;
            case HitTarget::Lang: return m_langButton;
            case HitTarget::Prefs: return m_prefsButton;
            case HitTarget::Mini: return m_miniButton;
            case HitTarget::Help: return m_helpButton;
            case HitTarget::StageBack: return m_stageBackButton;
            case HitTarget::StageForward: return m_stageForwardButton;
            case HitTarget::CopyLog: return m_copyButton;
            case HitTarget::LogExpand: return m_logExpandButton;
            case HitTarget::SafeMode: return m_safeModeButton;
            case HitTarget::Terminal: return m_terminalButton;
            case HitTarget::ImportConfig: return m_importButton;
            case HitTarget::ExportConfig: return m_exportButton;
            case HitTarget::ReplayTutorial: return m_tutorialButton;
            case HitTarget::CopyDiagnostics: return m_diagnosticsButton;
            case HitTarget::Credits: return m_creditsButton;
            case HitTarget::FloatToggle: return m_floatToggleButton;
            case HitTarget::FloatLook: return m_floatLookButton;
            case HitTarget::ClickSoundToggle: return m_clickSoundButton;
            case HitTarget::SoundLibrary: return m_soundLibraryButton;
            default: return nullptr;
        }
    }

    void AfterflowOverlay::pressTarget(HitTarget target) {
        m_pressedNode = nodeForTarget(target);
        if (m_pressedNode) {
            m_pressedNode->stopAllActions();
            m_pressedNode->runAction(CCEaseOut::create(CCScaleTo::create(0.06f, 0.93f), 2.f));
        }
    }

    void AfterflowOverlay::restorePressed() {
        glass::release();
        if (m_pressedNode) {
            m_pressedNode->stopAllActions();
            m_pressedNode->runAction(CCEaseBackOut::create(CCScaleTo::create(0.12f, 1.f)));
            m_pressedNode = nullptr;
        }
    }

    void AfterflowOverlay::performTarget(HitTarget target) {
        if (target == HitTarget::Tab) {
            playUiSound("afterflow-ui-tab.wav");
        }
        else if (target == HitTarget::Dismiss) {
            playUiSound("afterflow-ui-close.wav");
        }
        else if (target != HitTarget::None) {
            playUiSound("afterflow-ui-tap.wav");
        }

        if (target == HitTarget::Lang) {
            Mod::get()->setSettingValue<std::string>("ui-language", uiSpanish() ? "en" : "es");
            rebuildDeck();
            return;
        }

        if (target == HitTarget::Help) {
            showTabHelp(m_activeTab);
            return;
        }

        if (target == HitTarget::Mini) {
            Mod::get()->setSettingValue<bool>(MINI_MODE_KEY, true);
            closePanel();
            return;
        }

        if (target == HitTarget::Tab) {
            if (m_pressedStageSlot >= 0 && m_pressedStageSlot < TAB_COUNT) {
                m_activeTab = m_tabOrder[m_pressedStageSlot];
                applyTab();
                refresh();
            }
            return;
        }

        if (target == HitTarget::Theme) {
            if (m_pressedStageSlot >= 0 && m_pressedStageSlot < THEME_COUNT) {
                applyTheme(m_pressedStageSlot);
            }
            return;
        }

        if (target == HitTarget::ImportConfig) {
            importConfig();
            return;
        }

        if (target == HitTarget::ExportConfig) {
            exportConfig();
            return;
        }

        if (target == HitTarget::CopyDiagnostics) {
            bool const ok = copyDiagnosticsToClipboard();
            setConfigStatus(ok ? "diagnostics copied" : "diagnostics failed", ok);
            return;
        }

        if (target == HitTarget::SpamChip || target == HitTarget::SpamStep || target == HitTarget::SpamTile || target == HitTarget::SpamTileStep) {
            auto* mod = Mod::get();
            int const slot = m_pressedStageSlot;
            if (target == HitTarget::SpamChip && slot >= 0 && slot < SPAM_CHIP_COUNT) {
                static char const* const chipKeys[SPAM_CHIP_COUNT] = { "spam-enabled", "spam-quick-start", "spam-go-straight", "spam-match-speed" };
                mod->setSettingValue<bool>(chipKeys[slot], !mod->getSettingValue<bool>(chipKeys[slot]));
            }
            else if (target == HitTarget::SpamStep && slot >= 0 && slot < SPAM_STEP_COUNT * 2) {
                int const index = slot / 2;
                bool const plus = (slot % 2) == 1;
                if (index == 3) {
                    static char const* const paths[3] = { "level", "up", "down" };
                    auto current = mod->getSettingValue<std::string>("spam-wave-path");
                    int at = current == "up" ? 1 : (current == "down" ? 2 : 0);
                    at = (at + (plus ? 1 : 2)) % 3;
                    mod->setSettingValue<std::string>("spam-wave-path", paths[at]);
                }
                else {
                    static char const* const keys[3] = { "spam-trigger-cps", "spam-hold-percent", "spam-wave-angle" };
                    static int const lows[3] = { SPAM_TRIGGER_MIN, 10, 5 };
                    static int const highs[3] = { SPAM_TRIGGER_MAX, 90, 35 };
                    static int const steps[3] = { 1, 5, 5 };
                    int value = spamIntSetting(keys[index]) + (plus ? steps[index] : -steps[index]);
                    mod->setSettingValue<int64_t>(keys[index], std::clamp(value, lows[index], highs[index]));
                }
            }
            else if (target == HitTarget::SpamTile && slot >= 0 && slot < SM_COUNT) {
                auto key = spamKey("spam-mode-", static_cast<SpamMode>(slot));
                mod->setSettingValue<bool>(key, !mod->getSettingValue<bool>(key));
            }
            else if (target == HitTarget::SpamTileStep && slot >= 0 && slot < SM_COUNT * 2) {
                auto key = spamKey("spam-cps-", static_cast<SpamMode>(slot / 2));
                int value = spamIntSetting(key.c_str()) + ((slot % 2) == 1 ? 1 : -1);
                mod->setSettingValue<int64_t>(key, std::clamp(value, SPAM_CPS_MIN, SPAM_CPS_MAX));
            }
            spamReadSettings();
            refreshSpam();
            return;
        }

        if (target == HitTarget::FpsPage || target == HitTarget::SimpleMaster || target == HitTarget::SimpleBulk || target == HitTarget::SimpleOpt) {
            int const slot = m_pressedStageSlot;
            if (target == HitTarget::FpsPage) {
                if (slot == 0 || slot == 1) {
                    m_fpsPage = slot;
                }
            }
            else if (target == HitTarget::SimpleMaster) {
                bool const next = !simple::masterOn();
                simple::setMaster(next);
                say("simple mode {}", next ? "on" : "off");
            }
            else if (target == HitTarget::SimpleBulk) {
                if (slot == 0) {
                    simple::setAllButWave();
                }
                else if (slot == 1) {
                    simple::setNone();
                }
            }
            else if (slot >= 0 && slot < SIMPLE_OPT_COUNT) {
                simple::setOption(slot, !simple::optionOn(slot));
            }
            refreshFps();
            return;
        }

        if (target == HitTarget::FpsChip || target == HitTarget::FpsRes || target == HitTarget::FpsPreset) {
            int const slot = m_pressedStageSlot;
            if (target == HitTarget::FpsChip) {
                if (slot >= 0 && slot < 3) {
                    fps::setFilter(static_cast<fps::Filter>(slot));
                }
                else if (slot == 3 && fps::msaaSupported()) {
                    fps::setMsaa(!fps::msaa());
                }
            }
            else if (target == HitTarget::FpsRes && slot >= 0 && slot < 2) {
                fps::setResolution(fps::resolution() + (slot == 1 ? fps::RESOLUTION_STEP : -fps::RESOLUTION_STEP));
            }
            else if (target == HitTarget::FpsPreset && slot >= 0 && slot < FPS_PRESET_COUNT) {
                fps::setResolution(FPS_PRESETS[slot]);
            }
            refreshFps();
            return;
        }

        if (target == HitTarget::ModeTick) {
            static int const modeDeltas[4] = { -5, 5, -1, 1 };
            int const index = m_pressedStageSlot / 4;
            int const which = m_pressedStageSlot % 4;
            if (index < 0 || index >= MODE_TICK_COUNT || which < 0 || which >= 4) {
                refresh();
                return;
            }
            int const before = modeTicksAt(index);
            int const base = before > 0 ? before : stageTicksForMode(index);
            int const next = clampModeTicks(base + modeDeltas[which]);
            setModeTicksAt(index, next);
            setConfigStatus(fmt::format("{} -> {} ticks", MODE_TICK_NAMES[index], next).c_str(), true);
            refresh();
            return;
        }

        if (target == HitTarget::ModeTickReset) {
            setModeTicksAt(m_pressedStageSlot, 0);
            refresh();
            return;
        }

        if (target == HitTarget::ModeTicksAuto) {
            int const cleared = clearModeTicks();
            if (cleared > 0) {
                setConfigStatus("every mode follows the stage again", true);
            }
            refresh();
            return;
        }

        if (target == HitTarget::ReplayTutorial) {
            startTutorial();
            return;
        }

        if (target == HitTarget::Credits) {
            buildCreditsLayer();
            return;
        }

        if (target == HitTarget::FloatToggle) {
            bool const next = !Mod::get()->getSettingValue<bool>("mobile-floating-button");
            Mod::get()->setSettingValue<bool>("mobile-floating-button", next);
            if (m_floatToggleLabel) {
                locSet(m_floatToggleLabel, floatToggleText());
            }
            styleHeaderButton(m_floatToggleButton, m_floatToggleLabel, showFloatingLauncher());
            return;
        }

        if (target == HitTarget::ClickSoundToggle) {
            bool const next = !clickSoundOn();
            Mod::get()->setSettingValue<bool>("click-sound-enabled", next);
            if (m_clickSoundLabel) {
                locSet(m_clickSoundLabel, clickSoundText());
            }
            styleHeaderButton(m_clickSoundButton, m_clickSoundLabel, next);
            if (next) {
                playClickSound(true);
            }
            setConfigStatus(next ? "click sound on" : "click sound off", true);
            return;
        }

        if (target == HitTarget::SoundLibrary) {
            buildSoundLayer(true);
            return;
        }

        if (target == HitTarget::FloatLook) {
            Loader::get()->queueInMainThread([] {
                toggleAfterflowPanel();
                openSettingsPopup(Mod::get());
            });
            return;
        }

        if (target == HitTarget::Prefs) {
            buildPrefsLayer(1);
            return;
        }

        if (target == HitTarget::SafeMode) {
            bool const next = !safeModeOn();
            setSafeMode(next);
            if (m_safeModeLabel) {
                locSet(m_safeModeLabel, safeModeText());
                m_safeModeLabel->setScale(SETTINGS_BUTTON_SCALE * 1.45f);
                fitLabelToWidth(m_safeModeLabel, SAFE_MODE_WIDTH - 16.f);
            }
            styleSafeModeButton(m_safeModeButton, m_safeModeLabel, next);
            say("safe mode {}", next ? "on" : "off");
            return;
        }

        if (target == HitTarget::LogExpand) {
            buildLogLayer();
            return;
        }

        if (target == HitTarget::SettingsStep) {
            int const slot = m_pressedStageSlot;
            if (slot >= 0 && slot < 4) {
                int const cell = 1 + slot / 2;
                bool const plus = (slot % 2) == 1;
                char const* key = cell == 1 ? "ui-panel-scale" : "ui-font-scale";
                double const low = cell == 1 ? PANEL_SCALE_MIN : FONT_SCALE_MIN;
                double const high = cell == 1 ? PANEL_SCALE_MAX : FONT_SCALE_MAX;
                double value = Mod::get()->getSettingValue<double>(key) + (plus ? 0.05 : -0.05);
                value = std::round(std::clamp(value, low, high) * 100.0) / 100.0;
                Mod::get()->setSettingValue<double>(key, value);
                rebuildDeck();
            }
            return;
        }

        if (target == HitTarget::SettingsRow) {
            int const cell = m_pressedStageSlot;
            if (cell == 0) {
                if (!potatoMode()) {
                    Mod::get()->setSettingValue<bool>("ui-glow", !getUIGlow());
                    rebuildDeck();
                }
            }
            else if (cell == 3) {
                auto* mod = Mod::get();
                bool const wasPotato = potatoMode();
                bool const wasGlass = mod->getSettingValue<bool>("ui-glass");
                if (wasPotato) {
                    mod->setSettingValue<bool>("potato-mode", false);
                    mod->setSettingValue<bool>("ui-glass", false);
                }
                else if (wasGlass) {
                    mod->setSettingValue<bool>("potato-mode", true);
                }
                else {
                    mod->setSettingValue<bool>("ui-glass", true);
                    glass::captureBackdrop(this);
                }
                say("style: {}", potatoMode() ? "potato" : (mod->getSettingValue<bool>("ui-glass") ? "glass" : "classic"));
                rebuildDeck();
            }
            return;
        }

        switch (target) {
            case HitTarget::StageAdd: {
                loadCustomStages();
                if (static_cast<int>(g_customStages.size()) < CUSTOM_STAGE_LIMIT) {
                    int copyAll = state.isEnabled ? state.ticksAllModes : 8;
                    int copyWave = state.isEnabled ? state.ticksWaveMode : 8;
                    g_customStages.push_back({ clampCustomTicks(copyAll), clampCustomTicks(copyWave) });
                    saveCustomStages();
                    rebuildDeck();
                    setStageIndex(STAGE_TABLE_SIZE + static_cast<int>(g_customStages.size()) - 1);
                }
                break;
            }
            case HitTarget::CustomRemove: {
                loadCustomStages();
                int custom = state.stageIndex - STAGE_TABLE_SIZE;
                if (custom >= 0 && custom < static_cast<int>(g_customStages.size())) {
                    g_customStages.erase(g_customStages.begin() + custom);
                    saveCustomStages();
                    int nextIndex = custom > 0 ? STAGE_TABLE_SIZE + custom - 1 : STAGE_TABLE_SIZE - 2;
                    rebuildDeck();
                    setStageIndex(nextIndex);
                }
                break;
            }
            case HitTarget::StageKey:
                beginStageKeyCapture();
                break;
            case HitTarget::Logo:
                startTutorial();
                break;
            case HitTarget::TutorialSkip:
            case HitTarget::TutorialNext:
                break;
            case HitTarget::OrbToggle:
                setOrbBufferEnabled(!state.orbBufferEnabled);
                refresh();
                break;
            case HitTarget::TickField: {
                beginTickEdit(m_pressedStageSlot);
                break;
            }
            case HitTarget::TickSlider:
                break;
            case HitTarget::TickAdjust: {
                if (m_pressedStageSlot / 4 == 2) {
                    static int const orbDeltas[4] = { -5, -1, 1, 5 };
                    int const orbWhich = m_pressedStageSlot % 4;
                    int const orbBefore = state.orbBufferTicks;
                    setOrbBufferTicks(orbBefore + orbDeltas[orbWhich]);
                    refresh();
                    if (orbBefore <= CUSTOM_TICKS_SAFE && state.orbBufferTicks > CUSTOM_TICKS_SAFE) {
                        showHighTicksPopup();
                    }
                    break;
                }
                if (auto* custom = customStageFor(state.stageIndex)) {
                    static int const deltas[4] = { -5, -1, 1, 5 };
                    int row = m_pressedStageSlot / 4;
                    int which = m_pressedStageSlot % 4;
                    if (row >= 0 && row < 2 && which >= 0 && which < 4) {
                        int& ticks = row == 0 ? custom->ticksAll : custom->ticksWave;
                        int const before = ticks;
                        ticks = clampCustomTicks(ticks + deltas[which]);
                        saveCustomStages();
                        setStageIndex(state.stageIndex);
                        refresh();
                        if (before <= CUSTOM_TICKS_SAFE && ticks > CUSTOM_TICKS_SAFE) {
                            showHighTicksPopup();
                        }
                    }
                }
                break;
            }
            case HitTarget::Dismiss:
                closePanel();
                break;
            case HitTarget::CopyLog:
                copyLog();
                break;
            case HitTarget::Terminal:
                toggleTerminal();
                closePanel();
                break;
            case HitTarget::StageSlot:
                setStageIndex(m_pressedStageSlot);
                break;
            default:
                break;
        }
    }

    void AfterflowOverlay::setConfigStatus(std::string const& text, bool ok) {
        if (!m_configStatusLabel) {
            return;
        }
        m_configStatusLabel->stopAllActions();
        locSet(m_configStatusLabel, text.c_str());
        m_configStatusLabel->setColor(ok ? accentColor() : warningColor());
        m_configStatusLabel->setOpacity(255);
        m_configStatusLabel->runAction(CCSequence::create(
            CCDelayTime::create(2.0f),
            CallFuncExt::create([this] {
                if (m_configStatusLabel) {
                    locSet(m_configStatusLabel, "");
                }
            }),
            nullptr
        ));
    }

    void AfterflowOverlay::exportConfig() {
        std::string text = fmt::format(
            "{{\"groundHorizonTicks\":{},\"waveHorizonTicks\":{},\"spamGapTicks\":{},"
            "\"autoReleaseWindowTicks\":{},\"orbWindowTicks\":{},\"shipMaxDelayTicks\":{},"
            "\"shipSpamGapTicks\":{},\"robotHoldTicks\":{},"
            "\"orbBufferEnabled\":{},\"orbBufferTicks\":{}}}",
            state.groundHorizonTicks,
            state.waveHorizonTicks,
            state.spamGapTicks,
            state.autoReleaseWindowTicks,
            state.orbWindowTicks,
            state.shipMaxDelayTicks,
            state.shipSpamGapTicks,
            robotHoldHistory.pick(20, 50),
            state.orbBufferEnabled ? 1 : 0,
            state.orbBufferTicks
        );
        bool ok = geode::utils::clipboard::write(text.c_str());
        setConfigStatus(ok ? "exported to clipboard" : "export failed", ok);
    }

    void AfterflowOverlay::importConfig() {
        std::string text = geode::utils::clipboard::read();
        if (text.empty()) {
            setConfigStatus("clipboard is empty", false);
            return;
        }
        if (text.find('{') == std::string::npos) {
            setConfigStatus("clipboard is not a config", false);
            return;
        }

        int value = 0;
        int applied = 0;
        if (jsonInt(text, "groundHorizonTicks", value)) {
            state.groundHorizonTicks = std::clamp(value, 48, 240);
            ++applied;
        }
        if (jsonInt(text, "waveHorizonTicks", value)) {
            state.waveHorizonTicks = std::clamp(value, 20, 160);
            ++applied;
        }
        if (jsonInt(text, "spamGapTicks", value)) {
            state.spamGapTicks = std::clamp(value, 4, 40);
            ++applied;
        }
        if (jsonInt(text, "autoReleaseWindowTicks", value)) {
            state.autoReleaseWindowTicks = std::clamp(value, 1, 32);
            ++applied;
        }
        if (jsonInt(text, "orbWindowTicks", value)) {
            state.orbWindowTicks = std::clamp(value, 1, 64);
            ++applied;
        }
        if (jsonInt(text, "shipMaxDelayTicks", value)) {
            state.shipMaxDelayTicks = std::clamp(value, 0, 16);
            ++applied;
        }
        if (jsonInt(text, "shipSpamGapTicks", value)) {
            state.shipSpamGapTicks = std::clamp(value, 2, 40);
            ++applied;
        }
        if (jsonInt(text, "robotHoldTicks", value)) {
            robotHoldHistory.add(std::clamp(value, 1, 200));
            ++applied;
        }
        if (jsonInt(text, "orbBufferEnabled", value)) {
            state.orbBufferEnabled = value != 0;
            saveOrbBuffer();
            ++applied;
        }
        if (jsonInt(text, "orbBufferTicks", value)) {
            setOrbBufferTicks(value);
            ++applied;
        }

        if (applied == 0) {
            setConfigStatus("no known keys found", false);
            return;
        }

        setConfigStatus(fmt::format("imported {} values", applied), true);
        refresh();
    }

    std::vector<int>& AfterflowOverlay::modeSlots() {
    if (!m_modeSlotsLoaded) {
        m_modeSlotsLoaded = true;
        m_modeSlots.clear();
        std::string raw = Mod::get()->getSavedValue<std::string>("mode-slots", "");
        std::string piece;
        for (size_t index = 0; index <= raw.size(); ++index) {
            if (index == raw.size() || raw[index] == ',') {
                if (!piece.empty()) {
                    int value = 0;
                    for (size_t d = 0; d < piece.size(); ++d) {
                        char c = piece[d];
                        if (c >= '0' && c <= '9') { value = value * 10 + (c - '0'); }
                    }
                    m_modeSlots.push_back(std::clamp(value, 0, 7));
                }
                piece.clear();
            } else {
                piece += raw[index];
            }
        }
        if (m_modeSlots.empty()) {
            m_modeSlots = { 0, 1, 2, 3, 4, 5, 6, 7 };
        }
    }
    return m_modeSlots;
    }

    void AfterflowOverlay::saveModeSlots() {
    std::string raw;
    for (size_t index = 0; index < m_modeSlots.size(); ++index) {
        if (index > 0) { raw += ','; }
        raw += std::to_string(m_modeSlots[index]);
    }
    Mod::get()->setSavedValue<std::string>("mode-slots", raw);
    (void)Mod::get()->saveData();
    }

    void AfterflowOverlay::updateModeIcons() {
        if (!m_modeIconContainer) {
            return;
        }
        m_modeIconContainer->removeAllChildrenWithCleanup(true);
        m_modeIcons.clear();

        if (auto* iconBack = makeDrawNode()) {
            int slotCount = static_cast<int>(modeSlots().size());
            for (int index = 0; index <= slotCount; ++index) {
                bool isAdd = index == slotCount;
                drawCurvedRect(
                    iconBack,
                    CCRect(
                        MODE_ICON_STEP * static_cast<float>(index) + 3.f,
                        -MODE_ICON_SIZE * 0.5f - 4.f,
                        MODE_ICON_STEP - 6.f,
                        MODE_ICON_SIZE + 8.f
                    ),
                    5.f,
                    panelTint(isAdd ? 6 : 12),
                    color4(0, 0, 0, 0),
                    0.f
                );
            }
            m_modeIconContainer->addChild(iconBack, -1);
        }

        auto* manager = GameManager::get();
        if (!manager) {
            return;
        }

        int const frames[8] = {
            manager->getPlayerFrame(),
            manager->getPlayerShip(),
            manager->getPlayerBall(),
            manager->getPlayerBird(),
            manager->getPlayerDart(),
            manager->getPlayerRobot(),
            manager->getPlayerSpider(),
            manager->getPlayerSwing(),
        };
        IconType const types[8] = {
            IconType::Cube, IconType::Ship, IconType::Ball, IconType::Ufo,
            IconType::Wave, IconType::Robot, IconType::Spider, IconType::Swing,
        };
        ccColor3B primary = manager->colorForIdx(manager->getPlayerColor());
        ccColor3B secondary = manager->colorForIdx(manager->getPlayerColor2());

        float baseScale = MODE_ICON_SIZE / 40.f;
        auto& slots = modeSlots();
        m_modeIcons.assign(slots.size(), nullptr);
        for (int index = 0; index < static_cast<int>(slots.size()); ++index) {
            int mode = std::clamp(slots[index], 0, 7);
            auto* icon = SimplePlayer::create(1);
            if (!icon) {
                continue;
            }
            icon->updatePlayerFrame(frames[mode], types[mode]);
            icon->setColors(primary, secondary);
            icon->setAnchorPoint(CCPoint(0.5f, 0.5f));
            icon->setScale(baseScale);
            icon->setOpacity(110);
            icon->setPosition(CCPoint(MODE_ICON_STEP * (static_cast<float>(index) + 0.5f), 0.f));
            m_modeIconContainer->addChild(icon);
            m_modeIcons[index] = icon;
        }

        if (auto* plus = makeLabel("+", false, 0.62f, accentColor())) {
            plus->setAnchorPoint(CCPoint(0.5f, 0.5f));
            plus->setPosition(CCPoint(MODE_ICON_STEP * (static_cast<float>(slots.size()) + 0.5f), 0.f));
            m_modeIconContainer->addChild(plus, 2);
        }
    }

    void AfterflowOverlay::copyLog() {
        auto logs = recentLogSnapshot();
        std::string text;
        for (auto const& line : logs) {
            text += line;
            text += '\n';
        }
        if (text.empty()) {
            text = "no after dav activity yet\n";
        }
        bool didCopy = geode::utils::clipboard::write(text.c_str());
        if (m_copyLabel) {
            m_copyLabel->stopAllActions();
            locSet(m_copyLabel, didCopy ? "copied" : "failed");
            m_copyLabel->runAction(CCSequence::create(
                CCDelayTime::create(1.2f),
                CallFuncExt::create([this] {
                    if (m_copyLabel) {
                        locSet(m_copyLabel, "copy");
                    }
                }),
                nullptr
            ));
        }
    }

    void AfterflowOverlay::beginStageKeyCapture() {
        if (stageKeySetting(state.stageIndex).empty()) {
            return;
        }
        endTickEdit();
        restorePressed();
        g_stageKeyCapture = true;
        say("waiting for key press...");
        refresh();
    }

    void AfterflowOverlay::cancelStageKeyCapture() {
        if (!g_stageKeyCapture) {
            return;
        }
        if (!m_prefCapture.empty()) {
            cancelPrefCapture();
            return;
        }
        g_stageKeyCapture = false;
        say("key capture cancelled");
        refresh();
    }

    void AfterflowOverlay::applyStageKey(Keybind const& keybind, bool clear) {
        auto settingName = stageKeySetting(state.stageIndex);
        auto stageTitle = stageTitleAt(state.stageIndex);
        g_stageKeyCapture = false;
        if (settingName.empty()) {
            refresh();
            return;
        }
        std::vector<Keybind> bindings;
        if (!clear) {
            bindings.push_back(keybind);
        }
        if (auto setting = geode::cast::typeinfo_pointer_cast<KeybindSettingV3>(Mod::get()->getSetting(settingName))) {
            setting->setValue(bindings);
        }
        (void)Mod::get()->saveData();
        if (clear) {
            say("{} key cleared", stageTitle);
        }
        else {
            say("{} -> {}", lowercaseText(keybind.toString()), stageTitle);
        }
        refresh();
    }

    void AfterflowOverlay::pauseForPanel() {
        m_didPauseForPanel = false;
        auto* manager = GameManager::get();
        auto* gameLayer = manager ? manager->m_playLayer : nullptr;
        auto* runningScene = CCScene::get();
        if (!gameLayer || gameLayer->m_isPaused || !gameLayer->getParent() || !runningScene || typeinfo_cast<CCTransitionScene*>(runningScene)) {
            return;
        }
        m_didPauseForPanel = true;
        gameLayer->pauseGame(false);
        removePauseLayers();
        runAction(CCSequence::create(
            CCDelayTime::create(0.12f),
            CallFuncExt::create([this] {
                if (m_isOpen) {
                    removePauseLayers();
                }
            }),
            nullptr
        ));
    }

    void AfterflowOverlay::resumeFromPanel() {
        if (!m_didPauseForPanel) {
            return;
        }
        m_didPauseForPanel = false;
        removePauseLayers();
        auto* manager = GameManager::get();
        auto* gameLayer = manager ? manager->m_playLayer : nullptr;
        if (gameLayer && gameLayer->getParent() && gameLayer->m_isPaused) {
            gameLayer->resume();
        }
    }

    void AfterflowOverlay::removePauseLayers() {
        auto* scene = CCScene::get();
        if (!scene) {
            return;
        }
        for (int attempt = 0; attempt < 4; ++attempt) {
            auto* pauseLayer = findDescendant<PauseLayer>(scene);
            if (!pauseLayer) {
                break;
            }
            pauseLayer->removeFromParentAndCleanup(true);
        }
    }

    AfterflowOverlay* g_afterflowOverlay = nullptr;
    CCScene* g_afterflowOverlayScene = nullptr;

    AfterflowOverlay::~AfterflowOverlay() {
        if (g_afterflowOverlay == this) {
            g_afterflowOverlay = nullptr;
            g_afterflowOverlayScene = nullptr;
        }
    }

    AfterflowOverlay* activeAfterflowOverlay() {
        if (!g_afterflowOverlay) {
            return nullptr;
        }
        if (g_afterflowOverlayScene != CCScene::get()) {
            return nullptr;
        }
        return g_afterflowOverlay;
    }

    void detachAfterflowOverlay() {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->closePanel();
            overlay->removeFromParentAndCleanup(true);
        }
        g_afterflowOverlay = nullptr;
        g_afterflowOverlayScene = nullptr;
    }

    void refreshAfterflowOverlay() {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->refresh();
        }
    }

    void attachAllModesButton(CCScene* scene);
    void refreshPauseButtonHidden(CCScene* scene);

    constexpr int OVERLAY_TAG = fps::OVERLAY_TAG;

    AfterflowOverlay* claimSceneOverlay(CCScene* scene) {
        auto* children = scene ? scene->getChildren() : nullptr;
        if (!children) {
            return nullptr;
        }
        AfterflowOverlay* kept = nullptr;
        std::vector<CCNode*> extras;
        for (auto* child : CCArrayExt<CCNode*>(children)) {
            if (!child || child->getTag() != OVERLAY_TAG) {
                continue;
            }
            if (!kept) {
                kept = static_cast<AfterflowOverlay*>(child);
            }
            else {
                extras.push_back(child);
            }
        }
        for (auto* extra : extras) {
            extra->removeFromParentAndCleanup(true);
        }
        return kept;
    }

    void buildAfterflowOverlay(CCScene* scene) {
        if (!scene) {
            return;
        }
        if (g_afterflowOverlay && g_afterflowOverlayScene == scene) {
            return;
        }
        if (editorSceneActive(scene)) {
            g_inEditor = true;
            return;
        }
        if (typeinfo_cast<CCTransitionScene*>(scene)) {
            return;
        }
        if (auto* existing = claimSceneOverlay(scene)) {
            g_afterflowOverlay = existing;
            g_afterflowOverlayScene = scene;
            return;
        }
        static bool announcedBuild = false;
        if (!announcedBuild) {
            announcedBuild = true;
            log::info("after dav: building overlay on first scene");
        }
        auto* overlay = AfterflowOverlay::create();
        if (!overlay) {
            return;
        }
        overlay->setZOrder(9999);
        overlay->setTag(OVERLAY_TAG);
        scene->addChild(overlay);
        g_afterflowOverlay = overlay;
        g_afterflowOverlayScene = scene;
        attachAllModesButton(scene);
        static bool announcedAttach = false;
        if (!announcedAttach) {
            announcedAttach = true;
            log::info("after dav: overlay attached");
        }
    }

    void queueOverlayBuild(CCScene* scene, int attempts) {
        Loader::get()->queueInMainThread([scene, attempts] {
            auto* runningScene = CCScene::get();
            if (!runningScene) {
                return;
            }
            if (runningScene != scene) {
                if (attempts < 120) {
                    queueOverlayBuild(scene, attempts + 1);
                }
                return;
            }
            buildAfterflowOverlay(runningScene);
        });
    }

    void attachAfterflowOverlay(CCScene* scene) {
        if (!scene) {
            return;
        }
        if (g_afterflowOverlay && g_afterflowOverlayScene == scene) {
            return;
        }
        queueOverlayBuild(scene, 0);
    }

    void ensureAfterflowOverlay() {
        attachAfterflowOverlay(CCScene::get());
    }

    void scheduleAfterflowOverlay(CCNode* host) {
        if (!host) {
            return;
        }
        host->runAction(CCSequence::create(
            CCDelayTime::create(0.15f),
            CallFuncExt::create([] {
                ensureAfterflowOverlay();
            }),
            nullptr
        ));
    }

    void toggleAfterflowPanel() {
        if (inEditor() || g_stageKeyCapture) {
            return;
        }
        auto* scene = CCScene::get();
        if (!scene || typeinfo_cast<CCTransitionScene*>(scene)) {
            return;
        }
        auto* overlay = activeAfterflowOverlay();
        if (!overlay) {
            buildAfterflowOverlay(scene);
            overlay = activeAfterflowOverlay();
        }
        if (overlay) {
            overlay->togglePanel();
        }
    }

    void restoreObjects();

    void clearGhostObjectRefs(PlayerObject* ghostPlayer) {
        if (!ghostPlayer) {
            return;
        }
        auto clearPointer = [](auto& field) {
            if constexpr (std::is_pointer_v<std::remove_reference_t<decltype(field)>>) {
                field = nullptr;
            }
        };
        clearPointer(ghostPlayer->m_lastGroundObject);
        clearPointer(ghostPlayer->m_preLastGroundObject);
        clearPointer(ghostPlayer->m_maybeLastGroundObject);
        clearPointer(ghostPlayer->m_collidedObject);
        clearPointer(ghostPlayer->m_objectSnappedTo);
        clearPointer(ghostPlayer->m_currentSlope);
        clearPointer(ghostPlayer->m_currentSlope2);
        clearPointer(ghostPlayer->m_currentPotentialSlope);
        clearPointer(ghostPlayer->m_dashRing);
        clearPointer(ghostPlayer->m_touchedRing);
        clearPointer(ghostPlayer->m_touchedPad);
        clearPointer(ghostPlayer->m_lastActivatedPortal);
    }

    void dropGhosts() {
        restoreObjects();
        for (auto** ghostSlot : { &state.ghostPlayer1, &state.ghostPlayer2 }) {
            if (*ghostSlot) {
                clearGhostObjectRefs(*ghostSlot);
                (*ghostSlot)->removeFromParentAndCleanup(true);
                (*ghostSlot)->release();
                *ghostSlot = nullptr;
            }
        }
        if (state.ghostRenderLayer) {
            state.ghostRenderLayer->removeAllChildrenWithCleanup(true);
            state.ghostRenderLayer->release();
            state.ghostRenderLayer = nullptr;
        }
        state.ghostOwner = nullptr;
        state.isSimulating = false;
        state.isInjecting = false;
        state.rapidInputTicks = 0;
        state.wasAutoReleased = false;
        state.ghostLayerBaseIndex = 0;
        state.pathDrawNode = nullptr;
        resetPending();
    }

    PlayerObject* makeGhost(PlayLayer* gameLayer) {
        if (!state.ghostRenderLayer) {
            state.ghostRenderLayer = CCLayer::create();
            if (!state.ghostRenderLayer) {
                return nullptr;
            }
            state.ghostRenderLayer->retain();
        }
        auto* ghostPlayer = PlayerObject::create(1, 1, gameLayer, state.ghostRenderLayer, true);
        if (!ghostPlayer) {
            return nullptr;
        }
        ghostPlayer->retain();
        ghostPlayer->setPosition(CCPoint(0.f, 105.f));
        ghostPlayer->setVisible(false);
        ghostPlayer->m_playEffects = false;
        ghostPlayer->unscheduleUpdate();
        ghostPlayer->stopAllActions();
        state.ghostRenderLayer->addChild(ghostPlayer);
        return ghostPlayer;
    }

    void sweepGhostLayer() {
        if (!state.ghostRenderLayer) {
            return;
        }
        auto* childArray = state.ghostRenderLayer->getChildren();
        while (childArray && childArray->count() > state.ghostLayerBaseIndex) {
            auto* childNode = static_cast<CCNode*>(childArray->lastObject());
            if (!childNode) {
                break;
            }
            auto const countBefore = childArray->count();
            state.ghostRenderLayer->removeChild(childNode, true);
            childArray = state.ghostRenderLayer->getChildren();
            if (childArray && childArray->count() >= countBefore) {
                break;
            }
        }
    }

    void sendButton(PlayLayer* gameLayer, bool isDown, bool silent = false) {
        if (!gameLayer) {
            return;
        }
        state.isInjecting = true;
        state.hasAppliedInput = isDown;
        if (silent) {
            g_silentUntil = std::chrono::steady_clock::now() + std::chrono::milliseconds(100);
        }
        gameLayer->handleButton(isDown, 1, state.isFirstPlayer);
        state.isInjecting = false;
    }

    void pressGhost(PlayerObject* ghostPlayer, bool isDown, bool allowsOrbBoost = false) {
        (ghostPlayer == state.ghostPlayer1 ? state.isHeld1 : state.isHeld2) = isDown;
        if (isDown) {
            state.inOrbBoost = true;
            state.orbBoostAllowed = allowsOrbBoost;
            ghostPlayer->pushButton(PlayerButton::Jump);
            state.inOrbBoost = false;
            state.orbBoostAllowed = false;
        }
        else {
            ghostPlayer->releaseButton(PlayerButton::Jump);
        }
    }

    void copyState(PlayerObject* ghostPlayer, PlayerObject* realPlayer) {
        ghostPlayer->setVisible(false);
        if (state.fullSimulationState) {
            clearGhostObjectRefs(ghostPlayer);
        }
        ghostPlayer->resetTouchedRings(true);
        ghostPlayer->copyAttributes(realPlayer);
        ghostPlayer->m_playEffects = false;
        ghostPlayer->setScale(realPlayer->getScale());
        ghostPlayer->setContentSize(realPlayer->getContentSize());
        ghostPlayer->m_width = realPlayer->m_width;
        ghostPlayer->m_height = realPlayer->m_height;
        ghostPlayer->m_gravityMod = realPlayer->m_gravityMod;
        ghostPlayer->m_isOnGround = realPlayer->m_isOnGround;
        ghostPlayer->m_isUpsideDown = realPlayer->m_isUpsideDown;
        ghostPlayer->m_vehicleSize = realPlayer->m_vehicleSize;
        ghostPlayer->m_playerSpeed = realPlayer->m_playerSpeed;
        ghostPlayer->m_isDashing = realPlayer->m_isDashing;
        ghostPlayer->m_lastActivatedPortal = realPlayer->m_lastActivatedPortal;
        if (state.ghostHorizontalShift != 0.f) {

            CCPoint position = realPlayer->getPosition();
            position.x += state.ghostHorizontalShift;
            ghostPlayer->setPosition(position);
            ghostPlayer->m_position = position;
        }

        ghostPlayer->m_holdingButtons = realPlayer->m_holdingButtons;
        ghostPlayer->m_jumpBuffered = realPlayer->m_jumpBuffered;
        ghostPlayer->m_wasJumpBuffered = realPlayer->m_wasJumpBuffered;
        ghostPlayer->m_stateJumpBuffered = realPlayer->m_stateJumpBuffered;
        ghostPlayer->m_stateRingJump = realPlayer->m_stateRingJump;
        ghostPlayer->m_stateRingJump2 = realPlayer->m_stateRingJump2;
        ghostPlayer->m_wasRobotJump = realPlayer->m_wasRobotJump;
        ghostPlayer->m_touchedRing = realPlayer->m_touchedRing;
        ghostPlayer->m_touchedPad = realPlayer->m_touchedPad;
        ghostPlayer->m_touchedGravityPortal = realPlayer->m_touchedGravityPortal;

#ifndef AFTERFLOW_LEGACY_GEODE
        ghostPlayer->m_usedRings = realPlayer->m_usedRings;
#endif
        ghostPlayer->m_touchedRings = realPlayer->m_touchedRings;
        ghostPlayer->m_hasEverHitRing = realPlayer->m_hasEverHitRing;
        ghostPlayer->m_hasEverJumped = realPlayer->m_hasEverJumped;
        ghostPlayer->m_touchedCustomRing = realPlayer->m_touchedCustomRing;
        if (ghostPlayer->m_touchingRings && realPlayer->m_touchingRings) {
            ghostPlayer->m_touchingRings->removeAllObjects();
            for (auto* ring : CCArrayExt<RingObject*>(realPlayer->m_touchingRings)) {
                ghostPlayer->m_touchingRings->addObject(ring);
            }
        }
        if (!state.fullSimulationState) {
            return;
        }

        ghostPlayer->m_isShip = realPlayer->m_isShip;
        ghostPlayer->m_isBird = realPlayer->m_isBird;
        ghostPlayer->m_isBall = realPlayer->m_isBall;
        ghostPlayer->m_isDart = realPlayer->m_isDart;
        ghostPlayer->m_isRobot = realPlayer->m_isRobot;
        ghostPlayer->m_isSpider = realPlayer->m_isSpider;
        ghostPlayer->m_isSwing = realPlayer->m_isSwing;
        ghostPlayer->m_isGoingLeft = realPlayer->m_isGoingLeft;
        ghostPlayer->m_isSideways = realPlayer->m_isSideways;
        ghostPlayer->m_reverseSync = realPlayer->m_reverseSync;
        ghostPlayer->m_reverseRelated = realPlayer->m_reverseRelated;
        ghostPlayer->m_maybeReverseSpeed = realPlayer->m_maybeReverseSpeed;
        ghostPlayer->m_maybeReverseAcceleration = realPlayer->m_maybeReverseAcceleration;
        ghostPlayer->m_speedMultiplier = realPlayer->m_speedMultiplier;
        ghostPlayer->m_gravity = realPlayer->m_gravity;
        ghostPlayer->m_yStart = realPlayer->m_yStart;
        ghostPlayer->m_fixGravityBug = realPlayer->m_fixGravityBug;
        ghostPlayer->m_fixRobotJump = realPlayer->m_fixRobotJump;
        ghostPlayer->m_enable22Changes = realPlayer->m_enable22Changes;
        ghostPlayer->m_enableImpulseFix = realPlayer->m_enableImpulseFix;
        ghostPlayer->m_totalTime = realPlayer->m_totalTime;

        ghostPlayer->m_lastPosition = realPlayer->m_lastPosition;
        ghostPlayer->m_yVelocity = realPlayer->m_yVelocity;
        ghostPlayer->m_fallSpeed = realPlayer->m_fallSpeed;
        ghostPlayer->m_yVelocityBeforeSlope = realPlayer->m_yVelocityBeforeSlope;
        ghostPlayer->m_yVelocityRelated = realPlayer->m_yVelocityRelated;
        ghostPlayer->m_yVelocityRelated3 = realPlayer->m_yVelocityRelated3;
        ghostPlayer->m_groundYVelocity = realPlayer->m_groundYVelocity;
        ghostPlayer->m_accelerationOrSpeed = realPlayer->m_accelerationOrSpeed;
        ghostPlayer->m_isAccelerating = realPlayer->m_isAccelerating;
        ghostPlayer->m_maybeIsFalling = realPlayer->m_maybeIsFalling;
        ghostPlayer->m_isOnGround2 = realPlayer->m_isOnGround2;
        ghostPlayer->m_isOnGround3 = realPlayer->m_isOnGround3;
        ghostPlayer->m_isOnGround4 = realPlayer->m_isOnGround4;
        ghostPlayer->m_stateOnGround = realPlayer->m_stateOnGround;
        ghostPlayer->m_lastLandTime = realPlayer->m_lastLandTime;
        ghostPlayer->m_lastJumpTime = realPlayer->m_lastJumpTime;
        ghostPlayer->m_lastFlipTime = realPlayer->m_lastFlipTime;
        ghostPlayer->m_lastSpiderFlipTime = realPlayer->m_lastSpiderFlipTime;
        ghostPlayer->m_lastGroundedPos = realPlayer->m_lastGroundedPos;
        ghostPlayer->m_blackOrbRelated = realPlayer->m_blackOrbRelated;
        ghostPlayer->m_padRingRelated = realPlayer->m_padRingRelated;
        ghostPlayer->m_ringJumpRelated = realPlayer->m_ringJumpRelated;

        ghostPlayer->m_isOnSlope = realPlayer->m_isOnSlope;
        ghostPlayer->m_wasOnSlope = realPlayer->m_wasOnSlope;
        ghostPlayer->m_slopeVelocity = realPlayer->m_slopeVelocity;
        ghostPlayer->m_maybeUpsideDownSlope = realPlayer->m_maybeUpsideDownSlope;
        ghostPlayer->m_currentSlope = realPlayer->m_currentSlope;
        ghostPlayer->m_currentSlope2 = realPlayer->m_currentSlope2;
        ghostPlayer->m_currentPotentialSlope = realPlayer->m_currentPotentialSlope;
        ghostPlayer->m_isCollidingWithSlope = realPlayer->m_isCollidingWithSlope;
        ghostPlayer->m_collidingWithSlopeId = realPlayer->m_collidingWithSlopeId;
        ghostPlayer->m_slopeFlipGravityRelated = realPlayer->m_slopeFlipGravityRelated;
        ghostPlayer->m_slopeAngle = realPlayer->m_slopeAngle;
        ghostPlayer->m_slopeAngleRadians = realPlayer->m_slopeAngleRadians;
        ghostPlayer->m_slopeRotation = realPlayer->m_slopeRotation;
        ghostPlayer->m_currentSlopeYVelocity = realPlayer->m_currentSlopeYVelocity;
        ghostPlayer->m_isCurrentSlopeTop = realPlayer->m_isCurrentSlopeTop;
        ghostPlayer->m_slopeStartTime = realPlayer->m_slopeStartTime;
        ghostPlayer->m_slopeEndTime = realPlayer->m_slopeEndTime;
        ghostPlayer->m_slopeSlidingMaybeRotated = realPlayer->m_slopeSlidingMaybeRotated;
        ghostPlayer->m_stateDartSlide = realPlayer->m_stateDartSlide;

        ghostPlayer->m_lastGroundObject = realPlayer->m_lastGroundObject;
        ghostPlayer->m_preLastGroundObject = realPlayer->m_preLastGroundObject;
        ghostPlayer->m_maybeLastGroundObject = realPlayer->m_maybeLastGroundObject;
        ghostPlayer->m_collidedObject = realPlayer->m_collidedObject;
        ghostPlayer->m_objectSnappedTo = realPlayer->m_objectSnappedTo;
        ghostPlayer->m_snapDistance = realPlayer->m_snapDistance;
        ghostPlayer->m_lastCollisionBottom = realPlayer->m_lastCollisionBottom;
        ghostPlayer->m_lastCollisionTop = realPlayer->m_lastCollisionTop;
        ghostPlayer->m_lastCollisionLeft = realPlayer->m_lastCollisionLeft;
        ghostPlayer->m_lastCollisionRight = realPlayer->m_lastCollisionRight;
        ghostPlayer->m_collidedTopMinY = realPlayer->m_collidedTopMinY;
        ghostPlayer->m_collidedBottomMaxY = realPlayer->m_collidedBottomMaxY;
        ghostPlayer->m_collidedLeftMaxX = realPlayer->m_collidedLeftMaxX;
        ghostPlayer->m_collidedRightMinX = realPlayer->m_collidedRightMinX;

        ghostPlayer->m_dashX = realPlayer->m_dashX;
        ghostPlayer->m_dashY = realPlayer->m_dashY;
        ghostPlayer->m_dashAngle = realPlayer->m_dashAngle;
        ghostPlayer->m_dashStartTime = realPlayer->m_dashStartTime;
        ghostPlayer->m_dashRing = realPlayer->m_dashRing;
        ghostPlayer->m_dashFireFrame = realPlayer->m_dashFireFrame;

        ghostPlayer->m_stateForce = realPlayer->m_stateForce;
        ghostPlayer->m_stateForceVector = realPlayer->m_stateForceVector;
        ghostPlayer->m_affectedByForces = realPlayer->m_affectedByForces;
        ghostPlayer->m_stateBoostX = realPlayer->m_stateBoostX;
        ghostPlayer->m_stateBoostY = realPlayer->m_stateBoostY;
        ghostPlayer->m_stateHitHead = realPlayer->m_stateHitHead;
        ghostPlayer->m_stateFlipGravity = realPlayer->m_stateFlipGravity;
        ghostPlayer->m_stateNoAutoJump = realPlayer->m_stateNoAutoJump;
        ghostPlayer->m_stateScale = realPlayer->m_stateScale;
        ghostPlayer->m_maybeStateForce2 = realPlayer->m_maybeStateForce2;
    }

    InputKind kindOf(PlayerObject* playerObject) {
        if (!playerObject || playerObject->m_isShip) {
            return InputKind::Other;
        }
        if (playerObject->m_isDart) {
            return InputKind::Wave;
        }
        return playerObject->m_isRobot ? InputKind::Robot : InputKind::Tap;
    }

    void recordRealInput(bool isDown, PlayerObject* player1) {
        if (isDown) {
            lastPressTick = currentTick;
            lastPressKind = kindOf(player1);
            return;
        }
        if (lastPressTick < 0) {
            return;
        }
        int heldTicks = currentTick - lastPressTick;
        lastPressTick = -1;
        if (state.wasAutoReleased) {
            return;
        }
        switch (lastPressKind) {
            case InputKind::Tap: tapHoldHistory.add(heldTicks); break;
            case InputKind::Robot: robotHoldHistory.add(heldTicks); break;
            default: break;
        }
    }

    void forgetPress() {
        lastPressTick = -1;
    }

    int holdEstimate() {
        return tapHoldHistory.pick(st(12), 50);
    }

    void snapshotObject(GameObject* gameObject) {
        if (!gameObject || state.simulationUsedObjects.contains(gameObject)) {
            return;
        }
        state.simulationUsedObjects.insert(gameObject);
        gameObject->retain();
        ObjSnapshot snapshot { gameObject, gameObject->m_isActivated, nullptr, false, false, false, false };
        if (auto* effectObject = typeinfo_cast<EffectGameObject*>(gameObject)) {
            snapshot.effectObject = effectObject;
            snapshot.isActivatedByEffect = effectObject->m_activated;
            snapshot.byPlayer1 = effectObject->m_activatedByPlayer1;
            snapshot.byPlayer2 = effectObject->m_activatedByPlayer2;
            snapshot.animationTriggered = effectObject->m_animationTriggered;
        }
        state.objectSnapshots.push_back(snapshot);
    }

    void restoreObjects() {
        auto snapshots = std::move(state.objectSnapshots);
        state.objectSnapshots.clear();
        for (auto const& snapshot : snapshots) {
            if (!snapshot.gameObject) {
                continue;
            }
            snapshot.gameObject->m_isActivated = snapshot.isObjectActivated;
            if (snapshot.effectObject) {
                snapshot.effectObject->m_activated = snapshot.isActivatedByEffect;
                snapshot.effectObject->m_activatedByPlayer1 = snapshot.byPlayer1;
                snapshot.effectObject->m_activatedByPlayer2 = snapshot.byPlayer2;
                snapshot.effectObject->m_animationTriggered = snapshot.animationTriggered;
            }
            snapshot.gameObject->release();
        }
        state.simulationUsedObjects.clear();
        state.usedOrbs.clear();
        state.boostedOrbs.clear();
        state.simulationDisabledObjects.clear();
    }

    float orbDistanceSq(PlayerObject* playerObject, RingObject* ringObject) {
        if (!playerObject || !ringObject) {
            return 0.f;
        }
        CCPoint pointA = playerObject->getPosition();
        CCPoint pointB = ringObject->getPosition();
        float deltaX = pointA.x - pointB.x;
        float deltaY = pointA.y - pointB.y;
        return deltaX * deltaX + deltaY * deltaY;
    }

    void advanceGhost(PlayerObject* ghostPlayer, float deltaTime) {
        ghostPlayer->update(deltaTime);
        ghostPlayer->updateRotation(deltaTime);
    }

    bool circleHitsRect(float centerX, float centerY, float radius, CCRect const& rect) {
        float nearestX = std::clamp(centerX, rect.getMinX(), rect.getMaxX());
        float nearestY = std::clamp(centerY, rect.getMinY(), rect.getMaxY());
        float deltaX = centerX - nearestX;
        float deltaY = centerY - nearestY;
        return deltaX * deltaX + deltaY * deltaY <= radius * radius;
    }

    bool orientedBoxHitsRect(float centerX, float centerY, float halfU, float halfV, float angleRadians, CCRect const& rect) {
        float cosine = std::cos(angleRadians);
        float sine = std::sin(angleRadians);
        float absCos = std::fabs(cosine);
        float absSin = std::fabs(sine);
        float rectHalfW = rect.size.width * 0.5f;
        float rectHalfH = rect.size.height * 0.5f;
        float deltaX = rect.getMidX() - centerX;
        float deltaY = rect.getMidY() - centerY;
        if (std::fabs(deltaX) > rectHalfW + halfU * absCos + halfV * absSin) {
            return false;
        }
        if (std::fabs(deltaY) > rectHalfH + halfU * absSin + halfV * absCos) {
            return false;
        }
        if (std::fabs(deltaX * cosine + deltaY * sine) > halfU + rectHalfW * absCos + rectHalfH * absSin) {
            return false;
        }
        if (std::fabs(-deltaX * sine + deltaY * cosine) > halfV + rectHalfW * absSin + rectHalfH * absCos) {
            return false;
        }
        return true;
    }

    bool objectTouchesRect(GameObject* gameObject, CCRect const& rect) {
        CCRect const& bounds = gameObject->getObjectRect();
        if (!bounds.intersectsRect(rect)) {
            return false;
        }
        float centerX = bounds.getMidX();
        float centerY = bounds.getMidY();
        float boundsHalfW = bounds.size.width * 0.5f;
        float boundsHalfH = bounds.size.height * 0.5f;

        float radius = gameObject->m_objectRadius;
        if (radius > 0.f) {
            radius = std::min(radius, std::max(boundsHalfW, boundsHalfH));
            return circleHitsRect(centerX, centerY, radius, rect);
        }

        float angle = std::fmod(gameObject->getRotation(), 90.f);
        if (angle < 0.f) {
            angle += 90.f;
        }
        if (angle < 0.5f || angle > 89.5f) {
            return true;
        }
        float radians = CC_DEGREES_TO_RADIANS(gameObject->getRotation());
        float absCos = std::fabs(std::cos(radians));
        float absSin = std::fabs(std::sin(radians));
        float diff = absCos * absCos - absSin * absSin;
        float halfU;
        float halfV;
        if (std::fabs(diff) < 0.05f) {
            halfU = halfV = boundsHalfW / (absCos + absSin);
        }
        else {
            halfU = std::max(0.f, (boundsHalfW * absCos - boundsHalfH * absSin) / diff);
            halfV = std::max(0.f, (boundsHalfH * absCos - boundsHalfW * absSin) / diff);
        }
        return orientedBoxHitsRect(centerX, centerY, halfU, halfV, radians, rect);
    }

    void clearCollisionLog(CCDictionary* log) {
        if (log) {
            log->removeAllObjects();
        }
    }

    void checkGhost(PlayLayer* gameLayer, PlayerObject* ghostPlayer, float deltaTime) {
        clearCollisionLog(ghostPlayer->m_collisionLogTop);
        clearCollisionLog(ghostPlayer->m_collisionLogBottom);
        clearCollisionLog(ghostPlayer->m_collisionLogLeft);
        clearCollisionLog(ghostPlayer->m_collisionLogRight);
        gameLayer->checkCollisions(ghostPlayer, deltaTime, false);
    }

    bool isFlying(PlayerObject* playerObject) {
        return playerObject->m_isDart || playerObject->m_isBird || playerObject->m_isSwing || playerObject->m_isShip;
    }

    void releaseAutoClicks() {
        if (state.isAuto1) {
            if (!state.isHeld1 && state.ghostPlayer1) {
                state.ghostPlayer1->releaseButton(PlayerButton::Jump);
            }
            state.isAuto1 = false;
        }
        if (state.isAuto2) {
            if (!state.isHeld2 && state.ghostPlayer2) {
                state.ghostPlayer2->releaseButton(PlayerButton::Jump);
            }
            state.isAuto2 = false;
        }
    }

    enum class SimEnd { Ok, StopSearch };

    bool g_simulationTimedOut = false;
    constexpr int SIMULATION_TICK_CAP = 4800;

    int simulate(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, bool isDown, int horizonTicks, int releaseAfterTicks,
        int stopAtTick, SimEnd* simulationEnd) {
        *simulationEnd = SimEnd::Ok;
        if (!state.ghostPlayer1 || !player1 || !state.ghostPlayer1->getParent() || !gameLayer) {
            return horizonTicks;
        }
        if (g_simulationTimedOut) {
            *simulationEnd = SimEnd::StopSearch;
            return 0;
        }
        state.isSimulating = true;
        state.hasGhostDied = false;
        state.hasGhostHitPortal = false;
        state.firstOrbTouchTick = -1;
        state.orbUseTick = -1;
        state.firstOrbRingObject = nullptr;
        state.firstOrbPlayerObject = nullptr;
        state.orbCloseSampleTick = -1;
        state.orbTouchDistanceSquared = 0.f;
        state.orbCloseDistanceSquared = 0.f;
        state.pressOrbRingObject = nullptr;
        state.inputTickIndex = delayTicks;

        bool isSecondPlayer = isDual && state.ghostPlayer2 && player2;
        state.hasRealRectangle = state.ignoreTouchingObjects;
        state.harmlessObjects.clear();
        if (state.hasRealRectangle) {
            state.realRectanglePlayer1 = player1->getObjectRect();
            state.realRectanglePlayer2 = isSecondPlayer ? player2->getObjectRect() : state.realRectanglePlayer1;
        }
        copyState(state.ghostPlayer1, player1);
        if (isSecondPlayer) {
            copyState(state.ghostPlayer2, player2);
        }
        state.isHeld1 = state.isHeld2 = state.hasAppliedInput;
        state.isAuto1 = state.isAuto2 = false;
        state.autoReleaseTick1 = state.autoReleaseTick2 = -1;

        bool isWaveRun = player1->m_isDart || (isSecondPlayer && player2->m_isDart);
        if (state.waveVersion46Mode && isWaveRun && delayTicks > 0 && !state.skipPressHandling) {
            pressGhost(state.ghostPlayer1, !isDown);
            if (isSecondPlayer) {
                pressGhost(state.ghostPlayer2, !isDown);
            }
        }

        float deltaTime = state.tickLengthSeconds;
        if (!(deltaTime > 0.001f && deltaTime < 2.0f)) {
            deltaTime = TICK_DURATION;
        }

        bool isFlyingRun = isFlying(player1) || (isDual && player2 && isFlying(player2));
        bool isSpiderRun = state.spiderSmartEnabled && (player1->m_isSpider || (isSecondPlayer && player2->m_isSpider));
        bool isUfoRun = state.ufoSmartEnabled && (player1->m_isBird || (isSecondPlayer && player2->m_isBird));

        bool isBallRun = state.ballSmartEnabled && (player1->m_isBall || (isSecondPlayer && player2->m_isBall));
        int totalTicks = std::min(delayTicks + horizonTicks, SIMULATION_TICK_CAP);
        double const hardLimitMilliseconds = std::min(state.budgetMilliseconds * 1.6 + 1.0, budgetCeiling() * 1.2);
        bool timedOut = false;
        int survivedTicks = 0;
        int airborneTicks = 0;
        int groundedTicks = 0;
        int currentTick = 0;
        bool hasDied = false;
        bool isSafe = false;

        for (; currentTick < totalTicks; ++currentTick) {
            state.simulationTick = currentTick;
            if ((currentTick & 3) == 3 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - searchStartTime).count() > hardLimitMilliseconds) {
                timedOut = true;
                break;
            }

            if (currentTick == delayTicks && !state.skipPressHandling) {
                pressGhost(state.ghostPlayer1, isDown, true);
                if (isSecondPlayer) {
                    pressGhost(state.ghostPlayer2, isDown, true);
                }
            }
            if (state.retapTick >= 0) {
                int tick = currentTick - delayTicks - state.retapTick;
                if (tick == 0 || tick == 1 || tick == 5) {
                    pressGhost(state.ghostPlayer1, tick == 1);
                    if (isSecondPlayer) {
                        pressGhost(state.ghostPlayer2, tick == 1);
                    }
                }
            }
            if (isDown && releaseAfterTicks >= 0 && currentTick == delayTicks + releaseAfterTicks && state.ghostPlayer1->m_isDashing) {
                ++releaseAfterTicks;
            }
            if (releaseAfterTicks >= 0 && currentTick == delayTicks + releaseAfterTicks) {
                pressGhost(state.ghostPlayer1, !isDown);
                if (isSecondPlayer) {
                    pressGhost(state.ghostPlayer2, !isDown);
                }
            }
            float stepDeltaTime = currentTick == 0 ? deltaTime * state.firstStepScale : deltaTime;
            advanceGhost(state.ghostPlayer1, stepDeltaTime);
            if (isSecondPlayer) {
                advanceGhost(state.ghostPlayer2, stepDeltaTime);
            }
            releaseAutoClicks();
            if (state.hasGhostDied) {
                hasDied = true;
                break;
            }

            checkGhost(gameLayer, state.ghostPlayer1, deltaTime);
            if (!state.hasGhostDied && isSecondPlayer) {
                checkGhost(gameLayer, state.ghostPlayer2, deltaTime);
            }

            if (state.firstOrbRingObject && state.firstOrbPlayerObject && state.orbCloseSampleTick >= 0) {
                float orbDistanceSquared = orbDistanceSq(state.firstOrbPlayerObject, state.firstOrbRingObject);
                if (orbDistanceSquared < state.orbCloseDistanceSquared) {
                    state.orbCloseDistanceSquared = orbDistanceSquared;
                    state.orbCloseSampleTick = state.simulationTick;
                }
            }
            if (state.isProbing) {
                for (auto& probeOrb : state.probeOrbCandidates) {
                    float probeDistanceSquared = orbDistanceSq(probeOrb.playerObject, probeOrb.ringObject);
                    if (probeDistanceSquared < probeOrb.closeDistanceSquared) {
                        probeOrb.closeDistanceSquared = probeDistanceSquared;
                        probeOrb.closeSampleTick = state.simulationTick;
                    }
                }
            }
            if (state.hasGhostDied) {
                hasDied = true;
                break;
            }
            if (state.hasGhostHitPortal) {
                isSafe = currentTick >= delayTicks;
                break;
            }

            if (currentTick < delayTicks) {
                continue;
            }
            ++survivedTicks;
            if (survivedTicks >= stopAtTick) {
                break;
            }
            if (isFlyingRun && !isUfoRun) {
                continue;
            }
            if (state.probeFull) {
                continue;
            }

            bool isGrounded = state.ghostPlayer1->m_isOnGround && (!isSecondPlayer || state.ghostPlayer2->m_isOnGround);
            if (isGrounded && airborneTicks > 0) {
                state.hasBaseTouchedDown = true;
            }
            if (!isGrounded) {
                ++airborneTicks;
                groundedTicks = 0;
                continue;
            }

            if (isSpiderRun) {
                if (++groundedTicks >= st(SPIDER_LAND_TICKS)) {
                    isSafe = true;
                    break;
                }
                continue;
            }
            if (airborneTicks < st(isBallRun ? 2 : 6)) {
                continue;
            }
            if (groundedTicks > st(isBallRun ? 8 : 2)) {
                isSafe = true;
                break;
            }
            ++groundedTicks;
        }

        if ((hasDied || state.hasGhostHitPortal) && currentTick < delayTicks) {
            *simulationEnd = SimEnd::StopSearch;
        }
        if (timedOut) {
            g_simulationTimedOut = true;
            *simulationEnd = SimEnd::StopSearch;
            isSafe = false;
        }
        restoreObjects();
        state.ghostPlayer1->stopAllActions();
        if (state.ghostPlayer2) {
            state.ghostPlayer2->stopAllActions();
        }
        state.isSimulating = false;
        return isSafe ? horizonTicks : survivedTicks;
    }

    int simulateOrbs(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, bool isDown, int horizonTicks, int releaseAfterTicks,
        int stopAtTick, SimEnd* simulationEnd) {
        return simulate(gameLayer, player1, player2, isDual, delayTicks, isDown, horizonTicks, releaseAfterTicks, stopAtTick, simulationEnd);
    }

    double clickMs() {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - searchStartTime).count();
    }

    int fullWaveHorizon(bool isMini) {
        int waveHorizonTicks = std::clamp(state.waveHorizonTicks, 20, 160);
        return st(isMini ? std::max(20, waveHorizonTicks - 15) : waveHorizonTicks);
    }

    float orbSpriteRadius(RingObject* ringObject) {
        if (!ringObject) {
            return 16.f;
        }
        CCSize spriteSize = ringObject->getScaledContentSize();
        float orbRadius = std::max(spriteSize.width, spriteSize.height) * 0.5f;
        return std::max(orbRadius, 12.f);
    }

    bool isDashRing(RingObject* ringObject) {
        if (!ringObject) {
            return false;
        }
        int const objectId = ringObject->m_objectID;
        return objectId == 1704 || objectId == 1751;
    }

    int bufferOrb(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int horizonTicks, int releaseAfterTicks,
        int windowTicks, int* landingTick) {
        int const windowSimTicks = st(std::clamp(windowTicks, 1, ORB_BUFFER_MAX));
        SimEnd simulationEnd;
        state.orbClickEnabled = false;
        state.wasOrbTiming = false;
        state.intendedOrbObject = nullptr;
        state.probeOrbCandidates.clear();
        state.isProbing = true;
        state.skipPressHandling = true;
        state.probeFull = true;
        simulate(gameLayer, player1, player2, isDual, 0, true, windowSimTicks + 2, -1, windowSimTicks + 2, &simulationEnd);
        state.probeFull = false;
        state.skipPressHandling = false;
        state.isProbing = false;

        std::vector<ProbeOrb> reached;
        reached.reserve(state.probeOrbCandidates.size());
        for (auto const& probe : state.probeOrbCandidates) {
            if (probe.ringObject && probe.touchSampleTick >= 1 && probe.touchSampleTick <= windowSimTicks + 1) {
                reached.push_back(probe);
            }
        }
        std::sort(reached.begin(), reached.end(), [](ProbeOrb const& a, ProbeOrb const& b) {
            return a.touchSampleTick < b.touchSampleTick;
        });

        int const minSurviveTicks = std::min(horizonTicks, st(12));
        int tried = 0;
        for (auto const& orb : reached) {
            if (++tried > 4) {
                break;
            }
            int bestDelay = 0;
            int bestResult = -1;
            int const lowDelay = std::max(1, orb.touchSampleTick);
            int const highDelay = orb.touchSampleTick + st(3);
            for (int delay = lowDelay; delay <= highDelay; ++delay) {
                int result = simulate(gameLayer, player1, player2, isDual, delay, true, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);
                if (simulationEnd == SimEnd::StopSearch) {
                    break;
                }
                bool const fired = state.pressOrbRingObject == orb.ringObject && (state.orbUseTick >= 0 || delay > orb.touchSampleTick);
                if (!fired || result < minSurviveTicks) {
                    continue;
                }
                if (result > bestResult) {
                    bestResult = result;
                    bestDelay = delay;
                }
                if (result >= horizonTicks) {
                    break;
                }
            }
            if (bestDelay > 0) {
                *landingTick = bestResult;
                state.intendedOrbObject = orb.ringObject;
                state.orbClickEnabled = state.assumeOrbHits;
                if (state.explainEnabled) {
                    say("orb buffer: orb {} of {} reached at {}t, click +{}t -> {}t", tried, reached.size(), orb.touchSampleTick, bestDelay, bestResult);
                }
                return bestDelay;
            }
        }
        if (state.explainEnabled) {
            say("orb buffer: {} orb(s) in the {}t window, none worked", reached.size(), windowSimTicks);
        }
        state.orbClickEnabled = state.assumeOrbHits;
        return 0;
    }

    int alignOrb(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int horizonTicks, int releaseAfterTicks, int learnedDelay, int* landingTick, int windowOverride = 0) {
        int searchWindowTicks = windowOverride > 0
            ? st(std::clamp(windowOverride, 1, ORB_BUFFER_MAX))
            : st(std::clamp(state.orbWindowTicks, 1, 64));
        int foundTick = 0;
        SimEnd simulationEnd;
        state.orbClickEnabled = false;
        state.wasOrbTiming = false;
        state.intendedOrbObject = nullptr;

        if (learnedDelay > 0 && learnedDelay <= searchWindowTicks) {
            int learnedResult = simulate(gameLayer, player1, player2, isDual, learnedDelay, true, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);
            if (state.pressOrbRingObject && learnedResult >= horizonTicks) {
                *landingTick = learnedResult;
                state.intendedOrbObject = state.pressOrbRingObject;
                state.orbClickEnabled = state.assumeOrbHits;
                return learnedDelay;
            }
        }

        state.probeOrbCandidates.clear();
        state.isProbing = true;
        state.skipPressHandling = true;
        simulate(gameLayer, player1, player2, isDual, 0, true, searchWindowTicks + 2, -1, searchWindowTicks + 2, &simulationEnd);
        state.skipPressHandling = false;
        state.isProbing = false;
        std::string traceText;

        int currentResult = simulate(gameLayer, player1, player2, isDual, 0, true, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);
        RingObject* currentRing = state.pressOrbRingObject;
        bool currentUsesOrb = currentRing != nullptr;
        int maxDelayTicks = searchWindowTicks + st(4);

        constexpr float CLOSE_DISTANCE_FRACTION = 0.60f;
        ProbeOrb* targetProbe = nullptr;
        float targetDistanceSquared = 0.f;
        int targetCloseTick = -1;
        if (!currentUsesOrb) {
            for (auto& candidateProbe : state.probeOrbCandidates) {
                if (!candidateProbe.ringObject || candidateProbe.touchDistanceSquared <= 1e-6f) {
                    continue;
                }
                bool isAlreadyTouching = candidateProbe.touchSampleTick == 0;
                if (!isAlreadyTouching && candidateProbe.closeSampleTick > searchWindowTicks) {
                    continue;
                }
                if (candidateProbe.closeDistanceSquared > candidateProbe.touchDistanceSquared * (CLOSE_DISTANCE_FRACTION * CLOSE_DISTANCE_FRACTION)) {
                    continue;
                }

                if (isDashRing(candidateProbe.ringObject)) {
                    float orbRadius = orbSpriteRadius(candidateProbe.ringObject);
                    if (candidateProbe.closeDistanceSquared > orbRadius * orbRadius * 2.25f) {
                        continue;
                    }
                }
                if (!targetProbe || candidateProbe.closeDistanceSquared < targetDistanceSquared) {
                    targetProbe = &candidateProbe;
                    targetDistanceSquared = candidateProbe.closeDistanceSquared;
                    targetCloseTick = candidateProbe.closeSampleTick;
                }
            }
        }

        if (currentUsesOrb && currentResult < horizonTicks && state.orbTimingEnabled) {
            int closeTick = 0;
            for (auto const& timingProbe : state.probeOrbCandidates) {
                if (timingProbe.ringObject == currentRing) {
                    closeTick = timingProbe.closeSampleTick;
                    break;
                }
            }
            int timingLow = std::max(1, closeTick - 1);
            int timingHigh = std::min(closeTick + st(4), maxDelayTicks);
            int timingBestResult = -1;
            for (int timingDelay = timingLow; timingDelay <= timingHigh; ++timingDelay) {
                int timingResult = simulate(gameLayer, player1, player2, isDual, timingDelay, true, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);
                bool isTimingOrbUsed = state.pressOrbRingObject == currentRing;
                if (state.explainEnabled) {
                    traceText += fmt::format(" +{}:{}{}", timingDelay, timingResult, isTimingOrbUsed ? "o" : "-");
                }
                if (simulationEnd == SimEnd::StopSearch) {
                    break;
                }
                if (!isTimingOrbUsed || timingResult < std::min(horizonTicks, currentResult + st(12)) || timingResult <= timingBestResult) {
                    continue;
                }
                timingBestResult = timingResult;
                foundTick = timingDelay;
                *landingTick = timingResult;
                state.wasOrbTiming = true;
                if (timingResult >= horizonTicks) {
                    break;
                }
            }
            if (foundTick > 0) {
                state.intendedOrbObject = currentRing;
            }
        }
        else if (!currentUsesOrb && targetProbe && targetCloseTick >= 0 && targetCloseTick <= searchWindowTicks) {

            int nearBestResult = -1;
            int nearLow = std::max(1, targetCloseTick);
            int nearHigh = std::min(targetCloseTick + st(4), maxDelayTicks);
            for (int nearDelay = nearLow; nearDelay <= nearHigh; ++nearDelay) {
                int nearResult = simulate(gameLayer, player1, player2, isDual, nearDelay, true, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);
                bool isNearOrbUsed = state.pressOrbRingObject == targetProbe->ringObject;
                if (state.explainEnabled) {
                    traceText += fmt::format(" +{}:{}{}", nearDelay, nearResult, isNearOrbUsed ? "o" : "-");
                }
                if (simulationEnd == SimEnd::StopSearch) {
                    break;
                }
                if (!isNearOrbUsed || nearResult < std::min(currentResult, horizonTicks)) {
                    continue;
                }
                if (nearResult > nearBestResult) {
                    nearBestResult = nearResult;
                    foundTick = nearDelay;
                    *landingTick = nearResult;
                }
                if (nearResult >= horizonTicks) {
                    break;
                }
            }
            if (foundTick > 0) {
                state.intendedOrbObject = targetProbe->ringObject;
            }
        }

        if (currentUsesOrb) {
            state.intendedOrbObject = currentRing;
        }
        else if (targetProbe) {
            state.intendedOrbObject = targetProbe->ringObject;
        }
        if (state.explainEnabled) {
            say("orb: closest {} ({}), press now {} -> {}t |{} => {}", targetProbe ? targetCloseTick : -1,
                targetProbe && targetProbe->touchDistanceSquared > 1e-6f
                    ? std::sqrt(targetProbe->closeDistanceSquared / targetProbe->touchDistanceSquared) * 100.f
                    : 0.f,
                currentUsesOrb ? "uses it" : "misses it", currentResult, traceText.empty() ? " (nothing to try)" : traceText,
                foundTick > 0 ? fmt::format("+{}t", foundTick) : std::string("no pick"));
        }
        state.orbClickEnabled = state.assumeOrbHits;
        return foundTick;
    }

    int waveScore(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, bool isDown, int horizonTicks, int targetTick,
        SimEnd* simulationEnd) {
        int candidateResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, isDown, horizonTicks, -1, targetTick, simulationEnd);
        if (candidateResult >= targetTick || *simulationEnd == SimEnd::StopSearch) {
            return candidateResult;
        }
        for (int marginTicks : WAVE_TURN_MARGIN_TICKS) {
            int turnTick = candidateResult - st(marginTicks);
            if (turnTick < st(WAVE_MIN_TURN_TICKS)) {
                break;
            }
            int runLengthTicks = std::min(horizonTicks, turnTick + st(WAVE_ESCAPE_TICKS));
            SimEnd turnEndReason;
            int turnedTicks = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, isDown, runLengthTicks, turnTick, runLengthTicks, &turnEndReason);
            if (turnedTicks >= runLengthTicks) {
                if (state.captureKillerObject && state.baseEscapeTicks < 0) {
                    state.baseEscapeTicks = turnTick;
                    state.baseCrashTicks = candidateResult;
                }
                return horizonTicks;
            }
        }
        return candidateResult;
    }

    int robotScore(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, int horizonTicks, int targetTick, SimEnd* simulationEnd) {
        int usualHoldTicks = robotHoldHistory.pick(st(20), 50);
        int bestResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, horizonTicks, usualHoldTicks, targetTick, simulationEnd);
        robotUsedHoldTicks = usualHoldTicks;
        if (bestResult >= targetTick || *simulationEnd == SimEnd::StopSearch || isQuickScore) {
            return bestResult;
        }
        for (int holdTicks : ROBOT_HOLD_TICKS) {
            if (std::abs(st(holdTicks) - usualHoldTicks) < st(3)) {
                continue;
            }
            SimEnd trialSimulationEnd;
            int trialResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, horizonTicks, st(holdTicks), targetTick, &trialSimulationEnd);
            if (trialResult > bestResult) {
                bestResult = trialResult;
                robotUsedHoldTicks = st(holdTicks);
            }
            if (bestResult >= targetTick) {
                break;
            }
        }
        return bestResult;
    }

    int spiderScore(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, int horizonTicks, int releaseAfterTicks, int targetTick,
        SimEnd* simulationEnd) {
        int baseResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, horizonTicks, releaseAfterTicks, targetTick, simulationEnd);
        if (baseResult >= targetTick || *simulationEnd == SimEnd::StopSearch || isQuickScore) {
            return baseResult;
        }
        for (int marginTicks : SPIDER_RETAP_TICKS) {
            int retapTick = baseResult - st(marginTicks);
            if (retapTick < st(SPIDER_MIN_RETAP_TICKS)) {
                break;
            }
            int runLengthTicks = std::min(horizonTicks, retapTick + st(16));
            state.retapTick = retapTick;
            SimEnd retapSimulationEnd;
            int retappedTicks = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, runLengthTicks, releaseAfterTicks, runLengthTicks, &retapSimulationEnd);
            state.retapTick = -1;
            if (retappedTicks >= runLengthTicks) {
                if (state.captureKillerObject && state.baseEscapeTicks < 0) {
                    state.baseEscapeTicks = retapTick;
                    state.baseCrashTicks = baseResult;
                }
                return horizonTicks;
            }
        }
        return baseResult;
    }

    std::vector<int> delayLadder(int maxDelayTicks) {
        return makeDelayLadder(maxDelayTicks);
    }

    int searchSmallest(int horizonTicks, int maxDelayTicks, int baseDelay, int* landingTick, std::function<int(int, int, SimEnd*)> const& scoreFunction,
        double budgetMilliseconds = -1.0, bool isQuiet = false, bool needsFullSearch = false) {
        if (budgetMilliseconds < 0.0) {
            budgetMilliseconds = state.budgetMilliseconds;
        }
        using clock = std::chrono::steady_clock;
        auto startTime = clock::now();
        int targetTick = needsFullSearch ? horizonTicks : std::min(horizonTicks, baseDelay + st(12));
        debugBestDelay = 0;
        debugBestResult = -1;
        int previousDelay = 0;
        for (int candidateDelay : delayLadder(maxDelayTicks)) {
            SimEnd simulationEnd;
            int candidateResult = scoreFunction(candidateDelay, targetTick, &simulationEnd);
            if (candidateResult > debugBestResult) {
                debugBestResult = candidateResult;
                debugBestDelay = candidateDelay;
            }
            if (simulationEnd == SimEnd::StopSearch) {
                return 0;
            }
            if (candidateResult >= targetTick) {
                for (int refineDelay = previousDelay + 1; refineDelay < candidateDelay; ++refineDelay) {
                    SimEnd refineEnd;
                    int refineResult = scoreFunction(refineDelay, targetTick, &refineEnd);
                    if (refineEnd == SimEnd::StopSearch) {
                        break;
                    }
                    if (refineResult >= targetTick) {
                        candidateDelay = refineDelay;
                        candidateResult = refineResult;
                        break;
                    }
                }
                *landingTick = candidateResult;
                return candidateDelay;
            }
            previousDelay = candidateDelay;
            if (std::chrono::duration<double, std::milli>(clock::now() - startTime).count() > budgetMilliseconds) {
                if (!isQuiet) {
                    say("prediction budget hit at +{} ticks", candidateDelay);
                }
                return 0;
            }
        }
        return 0;
    }

    int searchTwoPass(int horizonTicks, int maxDelayTicks, int baseDelay, int* landingTick, std::function<int(int, int, SimEnd*)> const& scoreFunction,
        bool needsFullSearch = false) {
        isQuickScore = true;
        int candidateDelay = searchSmallest(horizonTicks, maxDelayTicks, baseDelay, landingTick, scoreFunction, state.budgetMilliseconds * 0.5, true, needsFullSearch);
        isQuickScore = false;
        if (candidateDelay > 0) {
            return candidateDelay;
        }
        double remainingBudget = state.budgetMilliseconds - clickMs();
        if (remainingBudget < 0.5) {
            say("prediction budget hit (quick pass only)");
            return 0;
        }
        return searchSmallest(horizonTicks, maxDelayTicks, baseDelay, landingTick, scoreFunction, remainingBudget, false, needsFullSearch);
    }

    int shipScore(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, bool isDown, int horizonTicks, int targetTick,
        SimEnd* simulationEnd) {
        int candidateResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, isDown, horizonTicks, -1, targetTick, simulationEnd);
        if (candidateResult >= targetTick || *simulationEnd == SimEnd::StopSearch) {
            return candidateResult;
        }
        for (int marginTicks : SHIP_RECOVERY_TICKS) {
            int turnTick = candidateResult - st(marginTicks);
            if (turnTick < st(WAVE_MIN_TURN_TICKS)) {
                break;
            }
            int runLengthTicks = std::min(horizonTicks, turnTick + st(WAVE_ESCAPE_TICKS));
            SimEnd turnEndReason;
            int turnedTicks = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, isDown, runLengthTicks, turnTick, runLengthTicks, &turnEndReason);
            if (turnedTicks >= runLengthTicks) {
                if (state.captureKillerObject && state.baseEscapeTicks < 0) {
                    state.baseEscapeTicks = turnTick;
                    state.baseCrashTicks = candidateResult;
                }
                return horizonTicks;
            }
        }
        return candidateResult;
    }

    int ufoScore(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, int delayTicks, int horizonTicks, int releaseAfterTicks, int targetTick,
        SimEnd* simulationEnd) {
        int baseResult = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, horizonTicks, releaseAfterTicks, targetTick, simulationEnd);
        if (baseResult >= targetTick || *simulationEnd == SimEnd::StopSearch || isQuickScore) {
            return baseResult;
        }
        for (int marginTicks : UFO_REFLAP_TICKS) {
            int reflapTick = baseResult - st(marginTicks);
            if (reflapTick < st(4)) {
                break;
            }
            int runLengthTicks = std::min(horizonTicks, reflapTick + st(20));
            state.retapTick = reflapTick;
            SimEnd reflapSimulationEnd;
            int reflappedTicks = simulateOrbs(gameLayer, player1, player2, isDual, delayTicks, true, runLengthTicks, releaseAfterTicks, runLengthTicks, &reflapSimulationEnd);
            state.retapTick = -1;
            if (reflappedTicks >= runLengthTicks) {
                if (state.captureKillerObject && state.baseEscapeTicks < 0) {
                    state.baseEscapeTicks = reflapTick;
                    state.baseCrashTicks = baseResult;
                }
                return horizonTicks;
            }
        }
        return baseResult;
    }

    int searchWave(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, bool isDown, int horizonTicks, int maxDelayTicks, int baseDelay,
        int* landingTick) {
        isMarginUsed = false;
        using clock = std::chrono::steady_clock;
        auto startTime = clock::now();
        int targetTick = std::min(horizonTicks, baseDelay + st(12));
        debugBestDelay = 0;
        debugBestResult = -1;
        int previousDelay = 0;
        for (int candidateDelay : delayLadder(maxDelayTicks)) {
            SimEnd simulationEnd;
            int candidateResult = waveScore(gameLayer, player1, player2, isDual, candidateDelay, isDown, horizonTicks, targetTick, &simulationEnd);
            if (candidateResult > debugBestResult) {
                debugBestResult = candidateResult;
                debugBestDelay = candidateDelay;
            }
            if (simulationEnd == SimEnd::StopSearch) {
                return 0;
            }
            if (candidateResult >= targetTick) {
                for (int refineDelay = previousDelay + 1; refineDelay < candidateDelay; ++refineDelay) {
                    SimEnd refineEnd;
                    int refineResult = waveScore(gameLayer, player1, player2, isDual, refineDelay, isDown, horizonTicks, targetTick, &refineEnd);
                    if (refineEnd == SimEnd::StopSearch) {
                        break;
                    }
                    if (refineResult >= targetTick) {
                        candidateDelay = refineDelay;
                        candidateResult = refineResult;
                        break;
                    }
                }
                *landingTick = candidateResult;
                if (state.waveMarginEnabled && candidateDelay + 2 <= maxDelayTicks) {
                    SimEnd firstSimulationEnd, secondSimulationEnd;
                    if (waveScore(gameLayer, player1, player2, isDual, candidateDelay + 1, isDown, horizonTicks, targetTick, &firstSimulationEnd) >= targetTick &&
                        waveScore(gameLayer, player1, player2, isDual, candidateDelay + 2, isDown, horizonTicks, targetTick, &secondSimulationEnd) >= targetTick) {
                        isMarginUsed = true;
                        return candidateDelay + 1;
                    }
                }
                return candidateDelay;
            }
            previousDelay = candidateDelay;
            if (std::chrono::duration<double, std::milli>(clock::now() - startTime).count() > state.budgetMilliseconds) {
                say("prediction budget hit at +{} ticks", candidateDelay);
                return 0;
            }
        }
        return 0;
    }

    int searchDelay(PlayLayer* gameLayer, PlayerObject* player1, PlayerObject* player2, bool isDual, bool isDown, bool hasWave, int horizonTicks, int maxDelayTicks,
        int releaseAfterTicks, int baseDelay, int* landingTick, bool needsFullSearch = false) {
        using clock = std::chrono::steady_clock;
        auto startTime = clock::now();
        auto hasExceededBudget = [&] {
            return std::chrono::duration<double, std::milli>(clock::now() - startTime).count() > state.budgetMilliseconds;
        };

        int targetTick = needsFullSearch ? horizonTicks : std::min(horizonTicks, baseDelay + st(12));
        debugBestDelay = 0;
        debugBestResult = -1;
        int waveBestDelay = 0;
        int waveBestResult = baseDelay;
        int previousDelay = 0;
        for (int candidateDelay : delayLadder(maxDelayTicks)) {
            SimEnd simulationEnd;
            int candidateResult = simulateOrbs(gameLayer, player1, player2, isDual, candidateDelay, isDown, horizonTicks, releaseAfterTicks, hasWave ? horizonTicks : targetTick, &simulationEnd);
            int const ladderPrevious = previousDelay;
            previousDelay = candidateDelay;
            if (candidateResult > debugBestResult) {
                debugBestResult = candidateResult;
                debugBestDelay = candidateDelay;
            }
            if (simulationEnd == SimEnd::StopSearch) {
                break;
            }
            if (hasWave) {

                if (candidateResult >= horizonTicks && candidateResult - baseDelay >= candidateDelay * 2 + 6) {
                    waveBestDelay = candidateDelay;
                    waveBestResult = candidateResult;
                    break;
                }
                if (candidateResult >= baseDelay + candidateDelay * 2 + 10 && candidateResult > waveBestResult + 2) {
                    waveBestDelay = candidateDelay;
                    waveBestResult = candidateResult;
                    if (candidateResult >= horizonTicks) {
                        break;
                    }
                }
            }
            else if (candidateResult >= targetTick) {
                for (int refineDelay = ladderPrevious + 1; refineDelay < candidateDelay; ++refineDelay) {
                    SimEnd refineEnd;
                    int refineResult = simulateOrbs(gameLayer, player1, player2, isDual, refineDelay, isDown, horizonTicks, releaseAfterTicks, targetTick, &refineEnd);
                    if (refineEnd == SimEnd::StopSearch) {
                        break;
                    }
                    if (refineResult >= targetTick) {
                        candidateDelay = refineDelay;
                        candidateResult = refineResult;
                        break;
                    }
                }

                SimEnd fullSearchEnd;
                if (candidateResult < horizonTicks && simulateOrbs(gameLayer, player1, player2, isDual, candidateDelay, isDown, horizonTicks, releaseAfterTicks, horizonTicks, &fullSearchEnd) < horizonTicks) {
                    for (int innerIndex = candidateDelay + 1; innerIndex <= maxDelayTicks && !hasExceededBudget(); ++innerIndex) {
                        SimEnd innerSimulationEnd;
                        int innerResult = simulateOrbs(gameLayer, player1, player2, isDual, innerIndex, isDown, horizonTicks, releaseAfterTicks, horizonTicks, &innerSimulationEnd);
                        if (innerSimulationEnd == SimEnd::StopSearch) {
                            break;
                        }
                        if (innerResult >= horizonTicks) {
                            *landingTick = innerResult;
                            return innerIndex;
                        }
                    }
                }
                *landingTick = candidateResult;
                return candidateDelay;
            }
            if (hasExceededBudget()) {
                say("prediction budget hit at +{} ticks", candidateDelay);
                break;
            }
        }
        if (hasWave && waveBestDelay > 0) {
            *landingTick = waveBestResult;
            return waveBestDelay;
        }
        return 0;
    }

    void queueInput(int tickCount, bool isDown) {
        state.queuedInputs.push_back({ tickCount, isDown });
    }

    bool interceptImpl(GJBaseGameLayer* baseGameLayer, bool isDown, bool isFirstPlayer) {
        if (inEditor()) {
            state.hasAppliedInput = isDown;
            return false;
        }
        clickStartTime = std::chrono::steady_clock::now();
        searchStartTime = clickStartTime;
        g_simulationTimedOut = false;
        g_searchWindowTicks = 0;
        g_advantageTicks = 0;
        clickBudget();
        auto* playLayer = GameManager::get()->m_playLayer;
        if (!playLayer || !playLayer->getParent()) {
            return false;
        }

        if (playLayer->m_isPaused) {
            state.hasAppliedInput = isDown;
            return false;
        }

        if (state.ghostPlayer1 && state.ghostOwner != playLayer) {
            dropGhosts();
        }

        auto* gameLevel = playLayer->m_level;
        bool isTwoPlayer = gameLevel && gameLevel->m_twoPlayerMode;
        if (isTwoPlayer && !isFirstPlayer && playLayer->m_gameState.m_isDualMode) {
            return false;
        }
        bool isDual = !isTwoPlayer && playLayer->m_gameState.m_isDualMode && playLayer->m_player2;

        state.isFirstPlayer = isFirstPlayer;
        state.hasRealInput = isDown;
        state.intendedOrbObject = nullptr;
        if (!state.isEnabled) {
            state.hasAppliedInput = isDown;
            return false;
        }
        if (playLayer->m_isPlatformer) {
            state.hasAppliedInput = isDown;
            return false;
        }
        if (!ensureGhosts(playLayer)) {
            state.hasAppliedInput = isDown;
            return false;
        }

        auto* player1 = baseGameLayer->m_player1;
        auto* player2 = isDual ? playLayer->m_player2 : nullptr;

        float midTickFraction = 0.f;
        if (state.clickBetweenFramesSync && state.isInRealUpdate && player1 && std::abs(state.tickDeltaX) > 0.01f) {
            midTickFraction = std::clamp((player1->getPosition().x - state.tickStartPositionX) / state.tickDeltaX, 0.f, 0.999f);
        }
        state.firstStepScale = 1.f - midTickFraction;
        struct FirstStepReset {
            ~FirstStepReset() {
                state.firstStepScale = 1.f;
            }
        } firstStepResetState;
        int earlyTicks = midTickFraction > 0.f ? 1 : 0;

        bool hasShip = player1 && (player1->m_isShip || (player2 && player2->m_isShip));
        if (!player1 || player1->m_isDead || (hasShip && !state.shipBufferEnabled)) {
            resetPending();
            state.hasAppliedInput = isDown;
            return false;
        }

        bool isOrbUnderClick = player1->m_touchingRings && player1->m_touchingRings->count() > 0;
        if (isDual && player2 && player2->m_touchingRings && player2->m_touchingRings->count() > 0) {
            isOrbUnderClick = true;
        }

        if (isDown && isOrbUnderClick && state.queuedInputs.empty()) {
            state.ticksSinceInput = 0;
            state.hasAppliedInput = isDown;
            return false;
        }

        if (isDown && state.queuedInputs.empty()) {
            state.releaseShiftTicks = 0;
        }

        bool isPlayer1Wave = player1->m_isDart;
        bool hasWave = isPlayer1Wave || (player2 && player2->m_isDart);
        bool isMini = (isPlayer1Wave && player1->m_vehicleSize < 1.f) || (player2 && player2->m_isDart && player2->m_vehicleSize < 1.f);

        int spamGapTicks = st(hasShip && !hasWave ? std::clamp(state.shipSpamGapTicks, 2, 40) : std::clamp(state.spamGapTicks, 4, 40));
        if (state.ticksSinceInput < spamGapTicks) {
            ++state.rapidInputTicks;
        }
        else {
            state.rapidInputTicks = 0;
        }
        state.ticksSinceInput = 0;
        bool hasUfo = player1->m_isBird || (player2 && player2->m_isBird);
        bool hasBall = player1->m_isBall || (player2 && player2->m_isBall);
        bool hasSwing = player1->m_isSwing || (player2 && player2->m_isSwing);
        if ((hasWave || hasShip || (hasUfo && state.ufoSmartEnabled) || (hasBall && state.ballSmartEnabled) || (hasSwing && state.swingSmartEnabled)) &&
            state.rapidInputTicks >= SPAM_STREAK_COUNT) {
            if (!state.queuedInputs.empty()) {
                for (size_t index = 0; index < state.queuedInputs.size(); ++index) {
                    state.queuedInputs[index].ticksRemaining = static_cast<int>(index);
                }
                if (state.queuedInputs.back().isDown != isDown) {
                    queueInput(static_cast<int>(state.queuedInputs.size()), isDown);
                }
                state.inputShiftTicks = 0;
                return true;
            }
            state.hasAppliedInput = isDown;
            return false;
        }

        if (!state.queuedInputs.empty()) {
            int afterTicks = state.queuedInputs.back().ticksRemaining;
            queueInput(std::max(state.inputShiftTicks - earlyTicks, afterTicks), isDown);
            return true;
        }

        if (!isPlayer1Wave) {
            bool hasRobot = player1->m_isRobot;
            bool hasSecondWave = false;
            if (player2 && !hasRobot) {
                hasSecondWave = player2->m_isDart;
                if (!hasSecondWave) {
                    hasRobot = player2->m_isRobot;
                }
            }
            bool isDashing = player1->m_isDashing || (player2 && player2->m_isDashing);
            if (!hasSecondWave && !isDown && !hasRobot && !isDashing && !hasShip) {
                if (state.releaseShiftTicks > 0) {
                    state.inputShiftTicks = state.releaseShiftTicks;
                    state.releaseShiftTicks = 0;
                    queueInput(state.inputShiftTicks, false);
                    return true;
                }
                state.hasAppliedInput = false;
                return false;
            }
        }

        bool hasFlyer = isFlying(player1) || (player2 && isFlying(player2));
        int const stageDelayTicks = hasWave ? state.ticksWaveMode : (hasShip ? std::clamp(state.shipMaxDelayTicks, 0, 16) : state.ticksAllModes);
        int const modeDelayTicks = modeTicksAt(activeModeIndex());
        int const baseDelayTicks = modeDelayTicks > 0 ? modeDelayTicks : stageDelayTicks;
        bool const orbBufferActive = state.orbBufferEnabled && state.orbBufferTicks > 0 && isDown && !hasWave && !hasShip;
        constexpr int HORIZON_CAP_TICKS = CUSTOM_TICKS_MAX + 48;
        int const reachTicks = std::max(baseDelayTicks, orbBufferActive ? state.orbBufferTicks : 0);
        int groundHorizon = std::clamp(state.groundHorizonTicks, 48, 240);
        if (!hasFlyer && reachTicks + 48 > groundHorizon) {
            groundHorizon = std::min(reachTicks + 48, HORIZON_CAP_TICKS);
        }
        int flyerHorizon = 48;
        if (hasFlyer && !hasShip && !hasWave && reachTicks > 32) {
            flyerHorizon = std::min(reachTicks + 16, HORIZON_CAP_TICKS);
        }
        int horizonTicks = st(hasFlyer ? flyerHorizon : groundHorizon);
        if (hasWave) {
            horizonTicks = fullWaveHorizon(isMini);
            if (baseDelayTicks > 60) {
                horizonTicks = std::max(horizonTicks, st(std::min(baseDelayTicks + 20, HORIZON_CAP_TICKS)));
            }
        }
        int maxDelayTicks = st(baseDelayTicks);
        g_advantageTicks = std::clamp(std::max(baseDelayTicks, orbBufferActive ? state.orbBufferTicks : 0), 0, CUSTOM_TICKS_MAX);
        g_searchWindowTicks = std::max(maxDelayTicks, orbBufferActive ? st(state.orbBufferTicks) : 0);
        bool const isFlyerSearch = hasWave || hasShip;
        double const advantageScale = advantageAt(g_advantageTicks).budgetScale;
        if (isFlyerSearch) {
            state.budgetMilliseconds = std::max(state.budgetMilliseconds, state.userBudgetMilliseconds * static_cast<double>(std::clamp(stepScale(), 1.f, 3.f)));
            state.budgetMilliseconds *= advantageScale * (1.0 + 0.5 * std::clamp(static_cast<double>(g_advantageTicks) / static_cast<double>(FLYER_SEARCH_SAFE_TICKS), 0.0, 1.0));
        }
        else {
            state.budgetMilliseconds *= advantageScale;
        }
        state.budgetMilliseconds = std::min(state.budgetMilliseconds, budgetCeiling());
        if (maxDelayTicks <= 0 && !orbBufferActive) {
            state.hasAppliedInput = isDown;
            return false;
        }

        bool hasAnyRobot = player1->m_isRobot || (player2 && player2->m_isRobot);
        int releaseAfterTicks = -1;
        if (isDown && !hasWave && !hasShip) {
            releaseAfterTicks = hasAnyRobot ? robotHoldHistory.pick(-1, 50) : holdEstimate();
        }

        bool isGrounded = player1->m_isOnGround && (!player2 || player2->m_isOnGround);
        bool const legacyOrbAlignOn = state.orbAlignEnabled && state.smartEnabled && (!isGrounded || state.orbAlignToGround);
        bool const orbAssistOn = orbBufferActive || legacyOrbAlignOn;
        if (isDown && !hasWave && !hasShip && orbAssistOn) {
            int orbLandingTick = 0;
            int candidateDelay = 0;
            if (orbBufferActive) {
                candidateDelay = bufferOrb(playLayer, player1, player2, isDual, horizonTicks, releaseAfterTicks, state.orbBufferTicks, &orbLandingTick);
            }
            if (candidateDelay <= 0 && legacyOrbAlignOn) {
                candidateDelay = alignOrb(playLayer, player1, player2, isDual, horizonTicks, releaseAfterTicks, 0, &orbLandingTick, 0);
            }
            if (candidateDelay > 0) {
                say("orb {} +{}t ({:g}f) -> {}t", state.wasOrbTiming ? "timing" : "press", candidateDelay, candidateDelay * TICK_DURATION, orbLandingTick);
                state.inputShiftTicks = candidateDelay;
                queueInput(candidateDelay - earlyTicks, isDown);
                return true;
            }
        }

        if (maxDelayTicks <= 0) {
            state.hasAppliedInput = isDown;
            return false;
        }

        g_simulationTimedOut = false;
        searchStartTime = std::chrono::steady_clock::now();
        SimEnd simulationEnd;
        bool isCubeStyleWave = hasWave;
        bool isRobotPress = isDown && hasAnyRobot && !hasWave && state.robotSmartEnabled;
        bool hasSpider = player1->m_isSpider || (player2 && player2->m_isSpider);
        bool isSpiderPress = isDown && hasSpider && !hasWave && !isRobotPress && state.spiderSmartEnabled;
        bool isUfoPress = isDown && hasUfo && !hasWave && !hasShip && state.ufoSmartEnabled;
        bool isSwingPress = isDown && hasSwing && !hasWave && !hasShip && !isUfoPress && state.swingSmartEnabled;
        isUfoPress = isUfoPress || isSwingPress;
        bool isShipInput = hasShip && !hasWave;

        state.hasBaseTouchedDown = false;
        int baseDelay = isCubeStyleWave ? waveScore(playLayer, player1, player2, isDual, 0, isDown, horizonTicks, horizonTicks, &simulationEnd)
                 : isRobotPress    ? robotScore(playLayer, player1, player2, isDual, 0, horizonTicks, horizonTicks, &simulationEnd)
                 : isSpiderPress   ? spiderScore(playLayer, player1, player2, isDual, 0, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd)
                 : isUfoPress      ? ufoScore(playLayer, player1, player2, isDual, 0, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd)
                 : isShipInput     ? shipScore(playLayer, player1, player2, isDual, 0, isDown, horizonTicks, horizonTicks, &simulationEnd)
                                 : simulateOrbs(playLayer, player1, player2, isDual, 0, isDown, horizonTicks, releaseAfterTicks, horizonTicks, &simulationEnd);

        std::string tickTagText = midTickFraction > 0.f ? fmt::format(" @{:.2f}", midTickFraction) : std::string();
        if (g_simulationTimedOut) {
            say("prediction time limit hit, click left alone");
            state.hasAppliedInput = isDown;
            return false;
        }
        if (baseDelay >= horizonTicks) {
            state.hasAppliedInput = isDown;
            return false;
        }

        bool isGroundPress = isDown && !hasFlyer && !hasAnyRobot && !hasSpider && !hasWave;
        if (isGroundPress && state.lateCrashTicks > 0 && baseDelay >= st(state.lateCrashTicks) && state.hasBaseTouchedDown) {
            state.hasAppliedInput = isDown;
            return false;
        }

        int landingTick = 0;
        int savedTick = 0;
        int neededTicks = (isGroundPress || isRobotPress || isUfoPress) ? horizonTicks : std::min(horizonTicks, baseDelay + st(12));

        savedTick = isCubeStyleWave ? searchWave(playLayer, player1, player2, isDual, isDown, horizonTicks, maxDelayTicks, baseDelay, &landingTick)
              : isRobotPress    ? searchTwoPass(horizonTicks, maxDelayTicks, baseDelay, &landingTick, [&](int candidateDelay, int targetTick, SimEnd* simulationEnd) {
                    return robotScore(playLayer, player1, player2, isDual, candidateDelay, horizonTicks, targetTick, simulationEnd);
                }, true)
              : isSpiderPress   ? searchTwoPass(horizonTicks, maxDelayTicks, baseDelay, &landingTick, [&](int candidateDelay, int targetTick, SimEnd* simulationEnd) {
                    return spiderScore(playLayer, player1, player2, isDual, candidateDelay, horizonTicks, releaseAfterTicks, targetTick, simulationEnd);
                })
              : isShipInput     ? searchSmallest(horizonTicks, maxDelayTicks, baseDelay, &landingTick, [&](int candidateDelay, int targetTick, SimEnd* simulationEnd) {
                    return shipScore(playLayer, player1, player2, isDual, candidateDelay, isDown, horizonTicks, targetTick, simulationEnd);
                })
              : isUfoPress      ? searchTwoPass(horizonTicks, maxDelayTicks, baseDelay, &landingTick, [&](int candidateDelay, int targetTick, SimEnd* simulationEnd) {
                    return ufoScore(playLayer, player1, player2, isDual, candidateDelay, horizonTicks, releaseAfterTicks, targetTick, simulationEnd);
                }, true)
                              : searchDelay(playLayer, player1, player2, isDual, isDown, hasWave, horizonTicks, maxDelayTicks, releaseAfterTicks, baseDelay, &landingTick,
                                    isGroundPress);

        if (g_simulationTimedOut && savedTick <= 0) {
            say("prediction time limit hit, click left alone");
            state.hasAppliedInput = isDown;
            return false;
        }

        if (savedTick <= 0) {
            say("no save: {}{} dies in {}t (max {}t, best +{}t -> {}t of {})", isDown ? "press" : "release", tickTagText, baseDelay, maxDelayTicks,
                debugBestDelay, debugBestResult, horizonTicks);
            state.hasAppliedInput = isDown;
            return false;
        }

        if (isDown && !state.skipPressHandling) {
            SimEnd verificationEnd;
            int verificationHorizonTicks = st(8);
            state.retapTick = -1;
            state.orbClickEnabled = false;
            simulate(playLayer, player1, player2, isDual, savedTick, isDown, verificationHorizonTicks, -1, verificationHorizonTicks, &verificationEnd);
            if (state.pressOrbRingObject != state.intendedOrbObject) {
                if (state.explainEnabled) {
                    say("orb save +{}t rejected: press would use {}, not the clicked orb", savedTick,
                        state.pressOrbRingObject ? "a different ring" : "no ring");
                }
                state.hasAppliedInput = isDown;
                return false;
            }
        }

        if (isRobotPress) {
            releaseAfterTicks = robotUsedHoldTicks;
        }
        say("saved {}{} +{}t ({:g}f)  {}->{}  [max {}]{}", isDown ? "press" : "release", tickTagText, savedTick, savedTick * TICK_DURATION, baseDelay, landingTick, maxDelayTicks,
            isCubeStyleWave && isMarginUsed ? std::string("  +margin")
            : isRobotPress ? fmt::format("  hold {}t", robotUsedHoldTicks) : std::string());
        state.inputShiftTicks = savedTick;
        queueInput(savedTick - earlyTicks, isDown);
        return true;
    }

    void rearmAssist() {
        state.isSimulating = false;
        state.isInjecting = false;
        state.retapTick = -1;
        state.skipPressHandling = false;
        state.isProbing = false;
        state.probeFull = false;
        state.firstStepScale = 1.f;
        state.rapidInputTicks = 0;
        state.ticksSinceInput = 999;
        state.wasAutoReleased = false;
        g_simulationTimedOut = false;
        g_advantageTicks = 0;
        g_searchWindowTicks = 0;
        isQuickScore = false;
        restoreObjects();
        resetPending();
        forgetPress();
    }

    bool intercept(GJBaseGameLayer* baseGameLayer, bool isDown, bool isFirstPlayer) {
        try {
            return interceptImpl(baseGameLayer, isDown, isFirstPlayer);
        }
        catch (std::exception const& error) {
            log::error("after dav: prediction failed: {}", error.what());
        }
        catch (...) {
            log::error("after dav: prediction failed");
        }
        state.isSimulating = false;
        state.isInjecting = false;
        state.retapTick = -1;
        state.skipPressHandling = false;
        state.isProbing = false;
        state.probeFull = false;
        restoreObjects();
        resetPending();
        state.hasAppliedInput = isDown;
        return false;
    }

    void setStageIndex(int stageIndex) {
        g_stageKeyCapture = false;
        int nextIndex = (stageIndex % stageTotalCount() + stageTotalCount()) % stageTotalCount();
        bool didChange = nextIndex != state.stageIndex;
        state.stageIndex = nextIndex;
        Mod::get()->setSavedValue("stage", state.stageIndex);
        resetPending();
        auto* gameLayer = GameManager::get()->m_playLayer;
        if (gameLayer && !state.wasAutoReleased && state.hasAppliedInput != state.hasRealInput) {
            sendButton(gameLayer, state.hasRealInput, true);
        }
        applyStage();
        rearmAssist();
        if (gameLayer) {
            ensureGhosts(gameLayer);
        }
        refreshAfterflowOverlay();
        if (didChange) {
            say("stage set -> {}", stageBanner());
        }
    }

    void cycleStage(int stageDirection = 1) {
        if (inEditor() || g_stageKeyCapture) {
            return;
        }
        int previousIndex = state.stageIndex;
        setStageIndex(previousIndex + stageDirection);
        if (state.stageIndex != previousIndex) {
            say("{} cycle -> {}", stageKey(), stageBanner());
        }
    }

    void jumpToStage(int stageIndex) {
        if (inEditor() || g_stageKeyCapture) {
            return;
        }
        if (stageIndex < 0 || stageIndex >= stageTotalCount()) {
            return;
        }
        if (stageIndex == state.stageIndex) {
            return;
        }
        setStageIndex(stageIndex);
        say("{} -> {}", stageKeyText(stageIndex), stageBanner());
    }

    void setupStageKeybinds() {
        static auto stageKeyInputListener = KeyboardInputEvent().listen([](KeyboardInputData& data) {
            if (data.action != KeyboardInputData::Action::Press) {
                return false;
            }
            if (g_stageKeyCapture) {
                return false;
            }
            Keybind pressed(data.key, data.modifiers);
            for (int stageIndex = 0; stageIndex < STAGE_TABLE_SIZE + CUSTOM_STAGE_LIMIT; ++stageIndex) {
                auto settingName = stageKeySetting(stageIndex);
                if (settingName.empty() || !keybindOnSetting(settingName, pressed)) {
                    continue;
                }
                jumpToStage(stageIndex);
                return true;
            }
            return false;
        });
        (void)stageKeyInputListener;
    }

    bool g_keyClickHeld[2] = { false, false };

    void keyClick(bool isDown, bool isFirstPlayer) {
        int const slot = isFirstPlayer ? 0 : 1;
        auto* gameLayer = GameManager::get()->m_playLayer;
        if (!gameLayer || !gameLayer->getParent()) {
            g_keyClickHeld[slot] = false;
            return;
        }
        if (isDown) {
            if (g_stageKeyCapture || gameLayer->m_isPaused || g_keyClickHeld[slot]) {
                return;
            }
            g_keyClickHeld[slot] = true;
        }
        else {
            if (!g_keyClickHeld[slot]) {
                return;
            }
            g_keyClickHeld[slot] = false;
        }
        gameLayer->handleButton(isDown, 1, isFirstPlayer);
    }

    void setupExtraKeybinds() {
        listenForKeybindSettingPresses(KEYBIND_CLICK_P1, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (!isRepeat) {
                keyClick(isDown, true);
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_CLICK_P2, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (!isRepeat) {
                keyClick(isDown, false);
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_STAGE_PREV, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                cycleStage(-1);
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_PERF_PROTECTION, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                bool const enabled = !perfProtectionOn();
                Mod::get()->setSettingValue<bool>("perf-protection", enabled);
                say("performance protection {}", enabled ? "on" : "off");
                refreshAfterflowOverlay();
            }
            return true;
        });
        listenForKeybindSettingPresses(KEYBIND_CLICK_SOUND, [](Keybind const&, bool isDown, bool isRepeat, double) {
            if (isDown && !isRepeat) {
                Mod::get()->setSettingValue<bool>("click-sound-enabled", !clickSoundOn());
                say("{}", clickSoundText());
                refreshAfterflowOverlay();
            }
            return true;
        });
    }

    void startCycleWatcher() {
        std::error_code errorCode;
        std::filesystem::remove(cycleTriggerPath(), errorCode);
        try {
            std::thread([] {
                while (true) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(100));
                    auto triggerPath = cycleTriggerPath();
                    std::error_code errorCode;
                    if (!std::filesystem::exists(triggerPath, errorCode) || errorCode) {
                        continue;
                    }
                    std::filesystem::remove(triggerPath, errorCode);
                    geode::queueInMainThread([] {
                        cycleStage();
                    });
                }
            }).detach();
        }
        catch (...) {
            log::warn("could not start cycle watcher");
        }
    }

    void deliverPending(PlayLayer* gameLayer, PlayerObject* playerObject) {
        if (gameLayer->m_isPaused) {
            return;
        }
        if (state.ticksSinceInput <= 998) {
            ++state.ticksSinceInput;
        }
        bool isTwoPlayer = gameLayer->m_level && gameLayer->m_level->m_twoPlayerMode;
        bool isDual = !isTwoPlayer && gameLayer->m_gameState.m_isDualMode && gameLayer->m_player2;
        if (!state.shipBufferEnabled && (playerObject->m_isShip || (isDual && gameLayer->m_player2->m_isShip))) {
            resetPending();
            if (state.hasAppliedInput != state.hasRealInput) {
                sendButton(gameLayer, state.hasRealInput);
            }
            return;
        }

        if (state.queuedInputs.empty()) {
            if (state.hasAppliedInput != state.hasRealInput) {
                sendButton(gameLayer, state.hasRealInput);
            }
            sweepGhostLayer();
            return;
        }

        while (!state.queuedInputs.empty() && state.queuedInputs.front().ticksRemaining <= 0) {
            bool isDown = state.queuedInputs.front().isDown;
            state.queuedInputs.pop_front();
            state.releaseShiftTicks = isDown ? state.inputShiftTicks : 0;
            if (isDown != state.hasAppliedInput) {
                sendButton(gameLayer, isDown);
            }
        }
        for (auto& queuedInput : state.queuedInputs) {
            --queuedInput.ticksRemaining;
        }
        if (state.queuedInputs.empty()) {
            state.inputShiftTicks = 0;
        }
    }
}

namespace {
    template <typename Step>
    void runGuarded(char const* label, Step&& step) {
        try {
            step();
        }
        catch (std::exception const& error) {
            log::warn("after dav: {} failed: {}", label, error.what());
        }
        catch (...) {
            log::warn("after dav: {} failed", label);
        }
    }
}

$on_mod(Loaded) {

    log::info("after dav: load start ({})", hostOSName());
    fps::setLogSink(appendTerminalLog);

    constexpr int STAGE_SCHEMA_VERSION = 2;
    int savedStageIndex = std::clamp(Mod::get()->getSavedValue<int>("stage", 0), 0, stageTotalCount() - 1);
    if (Mod::get()->getSavedValue<int>("stage-schema", 1) < STAGE_SCHEMA_VERSION) {
        if (savedStageIndex == 6) {
            savedStageIndex = stageTotalCount() - 1;
        }
        Mod::get()->setSavedValue("stage", savedStageIndex);
        Mod::get()->setSavedValue("stage-schema", STAGE_SCHEMA_VERSION);
    }
    state.stageIndex = savedStageIndex;
    if (!Mod::get()->getSavedValue<bool>("spam-defaults-313", false)) {
        for (int mode = 0; mode < SM_COUNT; ++mode) {
            Mod::get()->setSettingValue<int64_t>(spamKey("spam-cps-", static_cast<SpamMode>(mode)), SPAM_CPS_DEFAULT[mode]);
            Mod::get()->setSettingValue<bool>(spamKey("spam-mode-", static_cast<SpamMode>(mode)), true);
        }
        Mod::get()->setSettingValue<int64_t>("spam-trigger-cps", 6);
        Mod::get()->setSavedValue("spam-defaults-313", true);
    }
    if (!Mod::get()->getSavedValue<bool>("tutorial-402", false)) {
        Mod::get()->setSavedValue(TUTORIAL_DONE_KEY, false);
        Mod::get()->setSavedValue("tutorial-402", true);
    }
    if (!Mod::get()->getSavedValue<bool>("theme-red-402", false)) {
        Mod::get()->setSettingValue<ccColor3B>("ui-primary-color", ccColor3B(0xE5, 0x23, 0x2B));
        Mod::get()->setSettingValue<ccColor3B>("ui-secondary-color", ccColor3B(0xFF, 0x8A, 0x80));
        Mod::get()->setSettingValue<ccColor3B>("ui-surface-color", ccColor3B(0x17, 0x0C, 0x0D));
        Mod::get()->setSettingValue<ccColor3B>("ui-text-color", ccColor3B(0xF7, 0xE6, 0xE6));
        Mod::get()->setSavedValue("theme-red-402", true);
    }
    if (!Mod::get()->getSavedValue<bool>("theme-red-401", false)) {
        Mod::get()->setSettingValue<ccColor3B>("ui-primary-color", ccColor3B(0xE5, 0x23, 0x2B));
        Mod::get()->setSettingValue<ccColor3B>("ui-secondary-color", ccColor3B(0xFF, 0x8A, 0x80));
        Mod::get()->setSettingValue<ccColor3B>("ui-surface-color", ccColor3B(0x17, 0x0C, 0x0D));
        Mod::get()->setSettingValue<ccColor3B>("ui-text-color", ccColor3B(0xF7, 0xE6, 0xE6));
        Mod::get()->setSavedValue("theme-red-401", true);
    }
    runGuarded("settings", [] { readSettings(); });
    runGuarded("orb buffer", [] { loadOrbBuffer(); });
    runGuarded("stage", [] { applyStage(); });
    runGuarded("crash check", [] { detectLastSessionCrash(); });
    runGuarded("terminal cleanup", [] { removeLegacyTerminalLogs(); });
    runGuarded("terminal log", [] { resetTerminalLog(); });
    if (!isMobileHost()) {
        runGuarded("cycle watcher", [] { startCycleWatcher(); });
    }
    runGuarded("keybinds", [] { setupKeybinds(); });
    runGuarded("stage keybinds", [] { setupStageKeybinds(); });
    runGuarded("extra keybinds", [] { setupExtraKeybinds(); });
    static auto sceneListener = SceneEvent().listen([](CCScene* scene) {
        g_currentScene = scene;
        g_currentSceneIsEditor = scene && findDescendant<LevelEditorLayer>(scene) != nullptr;
        g_afterflowOverlay = nullptr;
        g_afterflowOverlayScene = nullptr;
        attachAfterflowOverlay(scene);
    });
    (void)sceneListener;
    if (!isMobileHost()) {
        listenForSettingChanges<bool>("terminal-enabled", [](bool enabled) {
            writeTerminalFlags();
            if (!enabled) {
                closeTerminal();
            }
        });
    }
    static auto primaryColorListener = listenForSettingChanges<ccColor3B>("ui-primary-color", [](ccColor3B) {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->rebuildDeck();
        }
    });
    static auto secondaryColorListener = listenForSettingChanges<ccColor3B>("ui-secondary-color", [](ccColor3B) {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->rebuildDeck();
        }
    });
    static auto panelScaleListener = listenForSettingChanges<double>("ui-panel-scale", [](double) {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->rebuildDeck();
        }
    });
    static auto fontScaleListener = listenForSettingChanges<double>("ui-font-scale", [](double) {
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->rebuildDeck();
        }
    });
    static auto glassListener = listenForSettingChanges<bool>("ui-glass", [](bool glassOn) {
        auto* overlay = activeAfterflowOverlay();
        if (overlay) {
            overlay->rebuildDeck();
        }
        if (glassOn) {
            glass::captureBackdrop(overlay);
        }
    });
    static auto updateCheckListener = listenForSettingChanges<bool>("update-check", [](bool) {
        Mod::get()->setSavedValue<std::string>(SKIPPED_UPDATE_KEY, "");
        (void)Mod::get()->saveData();
    });
    static auto potatoListener = listenForSettingChanges<bool>("potato-mode", [](bool potatoOn) {
        say("potato mode {}", potatoOn ? "on" : "off");
        if (auto* overlay = activeAfterflowOverlay()) {
            overlay->rebuildDeck();
            if (isMobileHost()) {
                overlay->rebuildLauncher();
            }
            if (!potatoOn) {
                glass::captureBackdrop(overlay);
            }
        }
    });
    if (isMobileHost()) {
        static auto launcherGlassListener = listenForSettingChanges<bool>("mobile-launcher-glass", [](bool) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildLauncher();
            }
        });
        static auto launcherOpacityListener = listenForSettingChanges<double>("mobile-launcher-opacity", [](double) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
        });
        static auto launcherSizeListener = listenForSettingChanges<double>("mobile-launcher-size", [](double) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
        });
        static auto launcherGlowListener = listenForSettingChanges<bool>("mobile-launcher-glow", [](bool) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
        });
        static auto launcherCustomColorListener = listenForSettingChanges<bool>("mobile-launcher-custom-color", [](bool) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
        });
        static auto launcherColorListener = listenForSettingChanges<ccColor3B>("mobile-launcher-color", [](ccColor3B) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
        });
        static auto launcherVisibleListener = listenForSettingChanges<bool>("mobile-floating-button", [](bool floating) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildDeck();
            }
            auto* scene = CCScene::get();
            if (!scene) {
                return;
            }
            if (floating) {
                if (auto* existing = scene->getChildByID("afterflow-all-modes-button"_spr)) {
                    existing->removeFromParentAndCleanup(true);
                }
            }
            else {
                attachAllModesButton(scene);
            }
        });
        static auto hidePauseListener = listenForSettingChanges<bool>("mobile-hide-pause-button", [](bool) {
            if (auto* overlay = activeAfterflowOverlay()) {
                overlay->rebuildLauncher();
            }
            if (auto* scene = CCScene::get()) {
                refreshPauseButtonHidden(scene);
            }
        });
        static auto allModesListener = listenForSettingChanges<bool>("mobile-button-all-modes", [](bool enabled) {
            auto* scene = CCScene::get();
            if (!scene) {
                return;
            }
            if (enabled) {
                attachAllModesButton(scene);
            }
            else if (auto* existing = scene->getChildByID("afterflow-all-modes-button"_spr)) {
                existing->removeFromParentAndCleanup(true);
            }
        });
        (void)launcherGlassListener;
        (void)launcherOpacityListener;
        (void)launcherSizeListener;
        (void)launcherGlowListener;
        (void)launcherCustomColorListener;
        (void)launcherColorListener;
        (void)launcherVisibleListener;
        (void)hidePauseListener;
        (void)allModesListener;
    }
    (void)primaryColorListener;
    (void)secondaryColorListener;
    (void)panelScaleListener;
    (void)fontScaleListener;
    (void)glassListener;
    say("starting mode: {}", stageBanner());
    say("{} cycles anywhere: 2/2 -> 4/4 -> 8/8 -> 16/8 -> 24/12 -> 32/16 -> 40/20 -> off", stageKey());
    if (isMobileHost()) {
        say("tap the After Dav logo to open the control deck");
    }
    else {
        say("{} opens the control deck", panelKey());
    }
    say("host os: {} ({})", hostOSName(), hostOSDescription());
    log::info("after dav: load complete");
}

namespace {
    class GhostSentinel;
}

namespace {
    class GhostSentinel : public CCNode {
    public:
        PlayLayer* owner = nullptr;

        static GhostSentinel* create(PlayLayer* playLayer) {
            auto* sentinel = new GhostSentinel();
            if (sentinel->init()) {
                sentinel->owner = playLayer;
                sentinel->autorelease();
                return sentinel;
            }
            delete sentinel;
            return nullptr;
        }

        void onExit() override {
            if (state.ghostOwner && state.ghostOwner == owner) {
                dropGhosts();
            }
            CCNode::onExit();
        }
    };
}

namespace {
    bool ensureGhosts(PlayLayer* gameLayer) {
        if (!gameLayer || !gameLayer->getParent() || state.isSimulating) {
            return false;
        }
        if (state.ghostPlayer1 && state.ghostPlayer2 && state.ghostRenderLayer && state.ghostOwner == gameLayer) {
            return true;
        }
        auto* runningScene = CCScene::get();
        if (!runningScene || typeinfo_cast<CCTransitionScene*>(runningScene)) {
            return false;
        }
        if (state.ghostPlayer1 || state.ghostPlayer2 || state.ghostRenderLayer) {
            dropGhosts();
        }
        auto* ghost1 = makeGhost(gameLayer);
        auto* ghost2 = makeGhost(gameLayer);
        state.ghostPlayer1 = ghost1;
        state.ghostPlayer2 = ghost2;
        if (!ghost1 || !ghost2 || !state.ghostRenderLayer) {
            dropGhosts();
            return false;
        }
        state.ghostOwner = gameLayer;
        if (auto* sentinel = GhostSentinel::create(gameLayer)) {
            gameLayer->addChild(sentinel);
        }
        state.ghostLayerBaseIndex = state.ghostRenderLayer->getChildrenCount();
        say("buffer restored | {}", stageText());
        return true;
    }
}

class $modify(BufPlayLayer, PlayLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("PlayLayer::destroyPlayer", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayLayer::playEndAnimationToPos", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayLayer::pauseGame", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayLayer::resume", MOD_HOOK_PRIORITY);
    }

    void destroyPlayer(PlayerObject* playerObject, GameObject* gameObject) {

        if (state.isSimulating || isGhost(playerObject)) {
            if (state.isSimulating) {
                state.hasGhostDied = true;
            }
            return;
        }
        bool wasAlreadyDead = playerObject && playerObject->m_isDead;
        PlayLayer::destroyPlayer(playerObject, gameObject);
        if (!playerObject || wasAlreadyDead || !playerObject->m_isDead) {
            return;
        }
        resetPending();
        state.hasAppliedInput = false;
        state.rapidInputTicks = 0;
        forgetPress();
    }

#ifdef AFTERFLOW_LEGACY_GEODE
    bool init(GJGameLevel* gameLevel, bool useReplay, bool dontCreateObjects) {
        dropGhosts();
        if (!PlayLayer::init(gameLevel, useReplay, dontCreateObjects)) {
            return false;
        }
#else
    bool init(GJGameLevel* gameLevel, bool dontCreateObjects) {
        dropGhosts();
        if (!PlayLayer::init(gameLevel, dontCreateObjects)) {
            return false;
        }
#endif
        g_inEditor = false;
        dropGhosts();
        readSettings();
        applyStage();
        auto* ghost1 = makeGhost(this);
        auto* ghost2 = makeGhost(this);
        if (!ghost1 || !ghost2 || !state.ghostRenderLayer) {
            dropGhosts();
            log::warn("after dav: could not create buffer players, buffering disabled for this level");
        }
        else {
            state.ghostPlayer1 = ghost1;
            state.ghostPlayer2 = ghost2;
            state.ghostOwner = this;
            if (auto* sentinel = GhostSentinel::create(this)) {
                this->addChild(sentinel);
            }
            state.ghostLayerBaseIndex = state.ghostRenderLayer->getChildrenCount();
            say("buffer ready | {} | {} cycles", stageText(), stageKey());
        }
        checkForUpdates(false);
        state.hasRealInput = false;
        state.hasAppliedInput = false;
        state.isFirstPlayer = true;
        state.ticksSinceInput = 999;
        state.rapidInputTicks = 0;
        state.wasAutoReleased = false;
        forgetPress();
        resetPending();
        scheduleAfterflowOverlay(this);
        return true;
    }

    void onQuit() {
        resetPending();
        dropGhosts();
        PlayLayer::onQuit();
    }

    void resetLevel() {
        spamReset();
        resetPending();
        forgetPress();
        state.hasAppliedInput = false;
        state.wasAutoReleased = false;
        PlayLayer::resetLevel();
        state.hasRealInput = false;
        state.hasAppliedInput = false;
        state.wasAutoReleased = false;
        state.rapidInputTicks = 0;
        state.ticksSinceInput = 999;
        resetPending();
        forgetPress();
    }

    void pauseGame(bool isUnfocused) {
        resetPending();
        state.rapidInputTicks = 0;
        state.ticksSinceInput = 999;
        state.wasAutoReleased = false;
        forgetPress();
        sweepGhostLayer();
        PlayLayer::pauseGame(isUnfocused);
    }

    void levelComplete() {
        if (!safeModeOn()) {
            PlayLayer::levelComplete();
            return;
        }
        bool const wasTestMode = m_isTestMode;
        m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = wasTestMode;
    }

    void resume() {
        resetPending();
        state.rapidInputTicks = 0;
        state.ticksSinceInput = 999;
        state.wasAutoReleased = false;
        forgetPress();
        sweepGhostLayer();
        PlayLayer::resume();
        ensureGhosts(this);
    }

    void playEndAnimationToPos(CCPoint targetPosition) {
        if (state.isSimulating) {
            return;
        }
        PlayLayer::playEndAnimationToPos(targetPosition);
    }
};

namespace {
    CCMenuItemSpriteExtra* findPauseSettingsButton(CCNode* root) {
        if (auto* byId = typeinfo_cast<CCMenuItemSpriteExtra*>(root->getChildByIDRecursive("options-button"))) {
            return byId;
        }
        auto* gearFrame = CCSpriteFrameCache::get()->spriteFrameByName("GJ_optionsBtn02_001.png");
        if (!gearFrame) {
            return nullptr;
        }
        std::function<CCMenuItemSpriteExtra*(CCNode*)> search = [&](CCNode* node) -> CCMenuItemSpriteExtra* {
            auto* children = node->getChildren();
            if (!children) {
                return nullptr;
            }
            for (auto* child : CCArrayExt<CCNode*>(children)) {
                if (auto* item = typeinfo_cast<CCMenuItemSpriteExtra*>(child)) {
                    if (auto* sprite = typeinfo_cast<CCSprite*>(item->getNormalImage())) {
                        if (sprite->isFrameDisplayed(gearFrame)) {
                            return item;
                        }
                    }
                }
                if (auto* found = search(child)) {
                    return found;
                }
            }
            return nullptr;
        };
        return search(root);
    }
}

namespace {
    constexpr char const* PAUSE_BUTTON_X_KEY = "pause-button-x";
    constexpr char const* PAUSE_BUTTON_Y_KEY = "pause-button-y";
    constexpr float PAUSE_BUTTON_DRAG_SLOP = 12.f;
    constexpr float PAUSE_BUTTON_TOUCH_PAD = 12.f;

    CCRect pauseSafeArea() {
        auto safeArea = geode::utils::getSafeAreaRect();
        if (safeArea.size.width <= 1.f || safeArea.size.height <= 1.f) {
            auto winSize = CCDirector::get()->getWinSize();
            safeArea = CCRect(0.f, 0.f, winSize.width, winSize.height);
        }
        return buttonArea(safeArea);
    }

    CCNode* makePauseButtonFace(float size) {
        auto* face = CCNode::create();
        if (!face) {
            return nullptr;
        }
        face->setContentSize(CCSize(size, size));
        face->setAnchorPoint(CCPoint(0.5f, 0.5f));

        for (int ring = 5; ring >= 1; --ring) {
            auto* copy = makeLogoMark(size);
            if (!copy) {
                break;
            }
            float const grow = 1.f + 0.048f * static_cast<float>(ring);
            copy->setScale(copy->getScale() * grow);
            copy->setAnchorPoint(CCPoint(0.5f, 0.5f));
            copy->setPosition(CCPoint(size * 0.5f, size * 0.5f));
            copy->setOpacity(static_cast<GLubyte>(14 + (5 - ring) * 14));
            copy->setBlendFunc({ GL_SRC_ALPHA, GL_ONE });
            face->addChild(copy, 0);
        }

        if (auto* logo = makeLogoMark(size)) {
            logo->setAnchorPoint(CCPoint(0.5f, 0.5f));
            logo->setPosition(CCPoint(size * 0.5f, size * 0.5f));
            face->addChild(logo, 1);
        }
        return face;
    }
}

class AfterflowPauseButton : public CCLayer {
public:
    static AfterflowPauseButton* create(float size, bool hideable = false) {
        auto* node = new AfterflowPauseButton();
        if (node) {
            node->m_hideable = hideable;
        }
        if (node && node->init(size)) {
            node->autorelease();
            return node;
        }
        CC_SAFE_DELETE(node);
        return nullptr;
    }

    void refreshHidden() {
        if (m_face) {
            m_face->setVisible(!(m_hideable && Mod::get()->getSettingValue<bool>("mobile-hide-pause-button")));
        }
    }

    void settleAt(CCPoint const& fallback) {
        auto safeArea = pauseSafeArea();
        CCPoint target = fallback;
        double savedX = Mod::get()->getSavedValue<double>(PAUSE_BUTTON_X_KEY, -1.0);
        double savedY = Mod::get()->getSavedValue<double>(PAUSE_BUTTON_Y_KEY, -1.0);
        if (savedX >= 0.0 && savedX <= 1.0 && savedY >= 0.0 && savedY <= 1.0) {
            CCPoint world(
                safeArea.getMinX() + static_cast<float>(savedX) * safeArea.size.width,
                safeArea.getMinY() + static_cast<float>(savedY) * safeArea.size.height
            );
            target = windowToLocal(world);
        }
        setHomePosition(target);
    }

    bool ccTouchBegan(CCTouch* touch, CCEvent*) override {
        if (!touch || !m_face) {
            return false;
        }
        CCPoint local = convertTouchToNodeSpace(touch);
        float const reach = m_size * 0.5f + PAUSE_BUTTON_TOUCH_PAD;
        float deltaX = local.x - m_home.x;
        float deltaY = local.y - m_home.y;
        if (deltaX * deltaX + deltaY * deltaY > reach * reach) {
            return false;
        }
        m_dragging = true;
        m_moved = false;
        m_dragStart = local;
        m_dragOffset = CCPoint(m_home.x - local.x, m_home.y - local.y);
        m_face->stopAllActions();
        m_face->runAction(CCScaleTo::create(0.08f, 0.9f));
        return true;
    }

    void ccTouchMoved(CCTouch* touch, CCEvent*) override {
        if (!m_dragging || !m_face || !touch) {
            return;
        }
        CCPoint local = convertTouchToNodeSpace(touch);
        float deltaX = local.x - m_dragStart.x;
        float deltaY = local.y - m_dragStart.y;
        if (!m_moved && deltaX * deltaX + deltaY * deltaY > PAUSE_BUTTON_DRAG_SLOP * PAUSE_BUTTON_DRAG_SLOP) {
            m_moved = true;
            m_face->stopAllActions();
            m_face->runAction(CCScaleTo::create(0.08f, 1.08f));
        }
        if (!m_moved) {
            return;
        }
        setHomePosition(CCPoint(local.x + m_dragOffset.x, local.y + m_dragOffset.y));
    }

    void ccTouchEnded(CCTouch* touch, CCEvent*) override {
        if (!m_dragging) {
            return;
        }
        m_dragging = false;
        if (m_face) {
            m_face->stopAllActions();
            m_face->runAction(CCScaleTo::create(0.1f, 1.f));
        }
        if (m_moved) {
            m_moved = false;
            savePosition();
            return;
        }

        Loader::get()->queueInMainThread([] {
            toggleAfterflowPanel();
        });
    }

    void ccTouchCancelled(CCTouch*, CCEvent*) override {
        m_dragging = false;
        m_moved = false;
        if (m_face) {
            m_face->stopAllActions();
            m_face->setScale(1.f);
        }
    }

protected:
    bool init(float size) {
        if (!CCLayer::init()) {
            return false;
        }
        auto winSize = CCDirector::get()->getWinSize();
        setContentSize(winSize);
        setAnchorPoint(CCPoint(0.f, 0.f));
        setPosition(CCPoint(0.f, 0.f));
        setTouchMode(kCCTouchesOneByOne);
        setTouchPriority(-1001);
        setTouchEnabled(true);

        m_size = size;
        m_home = CCPoint(winSize.width * 0.5f, winSize.height * 0.5f);
        m_face = makePauseButtonFace(size);
        if (m_face) {
            m_face->setPosition(m_home);
            addChild(m_face, 1);
            refreshHidden();
        }
        return true;
    }

private:
    void setHomePosition(CCPoint const& position) {
        m_home = position;
        clampHome();
        if (m_face) {
            m_face->setPosition(m_home);
        }
    }

    void clampHome() {
        auto safeArea = pauseSafeArea();
        CCPoint low = windowToLocal(CCPoint(safeArea.getMinX(), safeArea.getMinY()));
        CCPoint high = windowToLocal(CCPoint(safeArea.getMaxX(), safeArea.getMaxY()));
        float const margin = m_size * 0.5f + (longPhoneMode() ? 0.f : 2.f);
        float minX = std::min(low.x, high.x) + margin;
        float maxX = std::max(low.x, high.x) - margin;
        float minY = std::min(low.y, high.y) + margin;
        float maxY = std::max(low.y, high.y) - margin;
        if (maxX <= minX) {
            minX = maxX = (low.x + high.x) * 0.5f;
        }
        if (maxY <= minY) {
            minY = maxY = (low.y + high.y) * 0.5f;
        }
        m_home = CCPoint(std::clamp(m_home.x, minX, maxX), std::clamp(m_home.y, minY, maxY));
    }

    void savePosition() {
        CCPoint world = localToWindow(m_home);
        auto safeArea = pauseSafeArea();
        double normalizedX = (world.x - safeArea.getMinX()) / std::max(1.f, safeArea.size.width);
        double normalizedY = (world.y - safeArea.getMinY()) / std::max(1.f, safeArea.size.height);
        Mod::get()->setSavedValue(PAUSE_BUTTON_X_KEY, std::clamp(normalizedX, 0.0, 1.0));
        Mod::get()->setSavedValue(PAUSE_BUTTON_Y_KEY, std::clamp(normalizedY, 0.0, 1.0));
    }

    CCPoint windowToLocal(CCPoint const& world) {
        auto* parent = getParent();
        return parent ? parent->convertToNodeSpace(world) : world;
    }

    CCPoint localToWindow(CCPoint const& local) {
        auto* parent = getParent();
        return parent ? parent->convertToWorldSpace(local) : local;
    }

    float m_size = 0.f;
    CCPoint m_home;
    CCPoint m_dragStart;
    CCPoint m_dragOffset;
    bool m_dragging = false;
    bool m_moved = false;
    bool m_hideable = false;
    CCNode* m_face = nullptr;
};

class $modify(BufPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        if (!isMobileHost() || showFloatingLauncher()) {
            return;
        }
        if (Mod::get()->getSettingValue<bool>("mobile-button-all-modes")) {
            auto* runningScene = CCScene::get();
            if (runningScene && runningScene->getChildByID("afterflow-all-modes-button"_spr)) {
                return;
            }
        }
        if (this->getChildByID("afterflow-pause-button"_spr)) {
            return;
        }

        auto* settingsButton = findPauseSettingsButton(this);
        if (!settingsButton || !settingsButton->getParent()) {
            log::warn("after dav: could not find the settings button in the pause menu");
            return;
        }

        float scaleX = 1.f;
        float scaleY = 1.f;
        for (CCNode* node = settingsButton; node && node != this; node = node->getParent()) {
            scaleX *= node->getScaleX();
            scaleY *= node->getScaleY();
        }
        auto settingsContent = settingsButton->getContentSize();
        float width = settingsContent.width * scaleX;
        float height = settingsContent.height * scaleY;
        if (width <= 1.f || height <= 1.f) {
            return;
        }

        float size = std::min(width, height) * 0.9f;
        CCPoint worldPosition = settingsButton->getParent()->convertToWorldSpace(settingsButton->getPosition());
        CCPoint localPosition = this->convertToNodeSpace(worldPosition);

        float const gap = 8.f;
        CCPoint fallback(localPosition.x, localPosition.y - height * 0.5f - gap - size * 0.5f);
        if (fallback.y - size * 0.5f < 4.f) {
            fallback = CCPoint(localPosition.x - width * 0.5f - gap - size * 0.5f, localPosition.y);
        }

        auto* button = AfterflowPauseButton::create(size, true);
        if (!button) {
            return;
        }
        button->setID("afterflow-pause-button"_spr);
        this->addChild(button, 100);
        button->settleAt(fallback);
    }
};

namespace {
    void refreshPauseButtonHidden(CCScene* scene) {
        if (auto* allModes = typeinfo_cast<AfterflowPauseButton*>(scene->getChildByID("afterflow-all-modes-button"_spr))) {
            allModes->refreshHidden();
        }
        if (auto* pauseLayer = findDescendant<PauseLayer>(scene)) {
            if (auto* button = typeinfo_cast<AfterflowPauseButton*>(pauseLayer->getChildByID("afterflow-pause-button"_spr))) {
                button->refreshHidden();
            }
        }
    }

    void attachAllModesButton(CCScene* scene) {
        if (!scene || !isMobileHost() || showFloatingLauncher() || !Mod::get()->getSettingValue<bool>("mobile-button-all-modes")) {
            return;
        }
        std::string const buttonId = "afterflow-all-modes-button"_spr;
        if (scene->getChildByID(buttonId)) {
            return;
        }
        auto winSize = CCDirector::get()->getWinSize();
        float const size = 34.f * launcherSize();
        auto* button = AfterflowPauseButton::create(size, true);
        if (!button) {
            return;
        }
        button->setID(buttonId);
        scene->addChild(button, 9998);
        button->settleAt(CCPoint(winSize.width - size, winSize.height * 0.5f));
    }
}

class $modify(BufMenuLayer, MenuLayer) {
    bool init() {
        if (!MenuLayer::init()) {
            return false;
        }

        this->runAction(CCSequence::create(
            CCDelayTime::create(0.2f),
            CallFuncExt::create([] {

                log::info("after dav: menu ready");
                checkForUpdates(true);
                if (!showUpdatePopup()) {
                    showStartupNotice();
                }
            }),
            nullptr
        ));
        scheduleAfterflowOverlay(this);
        return true;
    }
};

class $modify(BufEditorLayer, LevelEditorLayer) {
    bool init(GJGameLevel* gameLevel, bool withoutUI) {
        bool isSuccess = LevelEditorLayer::init(gameLevel, withoutUI);
        g_inEditor = true;
        dropGhosts();
        detachAfterflowOverlay();
        return isSuccess;
    }

    void onExit() {
        g_inEditor = false;
        dropGhosts();
        LevelEditorLayer::onExit();
    }
};

class $modify(BufHardStreak, HardStreak) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("HardStreak::addPoint", MOD_HOOK_PRIORITY);
    }

    void addPoint(CCPoint touchPoint) {
        if (state.isSimulating) {
            return;
        }
        HardStreak::addPoint(touchPoint);
    }
};

class $modify(BufEffectGameObject, EffectGameObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("EffectGameObject::triggerObject", MOD_HOOK_PRIORITY);
    }

    void triggerObject(GJBaseGameLayer* gameLayer, int uniqueId, GameIntList const* remapKeyVector) {
        if (state.isSimulating) {
            return;
        }
        EffectGameObject::triggerObject(gameLayer, uniqueId, remapKeyVector);
    }
};

class $modify(BufGameObject, GameObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("GameObject::playShineEffect", MOD_HOOK_PRIORITY);
    }

    void playShineEffect() {
        if (state.isSimulating) {
            return;
        }
        GameObject::playShineEffect();
    }
};

class $modify(BufRingObject, RingObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("RingObject::spawnCircle", MOD_HOOK_PRIORITY);
    }

    void spawnCircle() {
        if (state.isSimulating) {
            return;
        }
        RingObject::spawnCircle();
    }
};

class $modify(BufPlayerObject, PlayerObject) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("PlayerObject::playSpiderDashEffect", MOD_HOOK_PRIORITY);

        (void)self.setHookPriority("PlayerObject::update", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::pushButton", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::releaseButton", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::incrementJumps", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::ringJump", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::playDeathEffect", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("PlayerObject::playerDestroyed", MOD_HOOK_PRIORITY);
    }

    bool pushButton(PlayerButton button) {
        if (button == PlayerButton::Jump && !state.isSimulating && !isGhost(this)) {
            auto* gameLayer = GameManager::get()->m_playLayer;
            if (gameLayer && (this == gameLayer->m_player1 || this == gameLayer->m_player2)
                && std::chrono::steady_clock::now() >= g_silentUntil) {
                g_soundHeld = true;
                playClickSound();
            }
        }
        return PlayerObject::pushButton(button);
    }

    bool releaseButton(PlayerButton button) {
        if (button == PlayerButton::Jump && !state.isSimulating && !isGhost(this)) {
            auto* gameLayer = GameManager::get()->m_playLayer;
            if (gameLayer && (this == gameLayer->m_player1 || this == gameLayer->m_player2)
                && std::chrono::steady_clock::now() >= g_silentUntil) {
                playReleaseSound();
            }
        }
        return PlayerObject::releaseButton(button);
    }

    void update(float deltaTime) {
        if (state.isSimulating) {
            PlayerObject::update(deltaTime);
            return;
        }
        auto* gameLayer = GameManager::get()->m_playLayer;
        if (gameLayer && this == gameLayer->m_player1 && !gameLayer->m_isPaused) {
            ++currentTick;
            if (g_spamActive) {
                spamTick(gameLayer, this, static_cast<unsigned>(currentTick));
            }
            if (state.isEnabled && !g_spamActive) {
                deliverPending(gameLayer, this);
            }
        }

        bool isFirstPlayer = gameLayer && this == gameLayer->m_player1;
        if (isFirstPlayer) {
            sampleFrameGuard();

            state.tickStartPositionX = getPosition().x;
            state.isInRealUpdate = true;
        }
        PlayerObject::update(deltaTime);
        if (isFirstPlayer) {
            state.isInRealUpdate = false;
            float deltaX = getPosition().x - state.tickStartPositionX;
            if (std::abs(deltaX) > 0.01f) {
                state.tickDeltaX = deltaX;
            }
            if (deltaTime > 0.f) {
                float average = state.tickLengthSeconds;
                state.tickLengthSeconds = (average > 0.f && std::abs(deltaTime - average) < average * 0.3f) ? average * 0.9f + deltaTime * 0.1f : deltaTime;
            }
        }
        if (gameLayer && !isGhost(this)) {
            if (this == gameLayer->m_player1) {
                simple::tickPlayer(this, 0);
            }
            else if (this == gameLayer->m_player2) {
                simple::tickPlayer(this, 1);
            }
        }
    }

    void incrementJumps() {
        if (state.isSimulating) {
            return;
        }
        PlayerObject::incrementJumps();
    }

    bool ghostEffect() {
        return state.isSimulating && isGhost(this);
    }

    bool fxOff(simple::Opt option) {
        return ghostEffect() || (!state.isSimulating && simple::active(option));
    }

    void spawnCircle() {
        if (!fxOff(simple::Opt::Rings)) PlayerObject::spawnCircle();
    }

    void spawnDualCircle() {
        if (!fxOff(simple::Opt::Rings)) PlayerObject::spawnDualCircle();
    }

    void spawnPortalCircle(ccColor3B portalColor, float initialRadius) {
        if (!fxOff(simple::Opt::Rings)) PlayerObject::spawnPortalCircle(portalColor, initialRadius);
    }

    void spawnScaleCircle() {
        if (!fxOff(simple::Opt::Rings)) PlayerObject::spawnScaleCircle();
    }

    void playBumpEffect(int gameObjectType, GameObject* gameObject) {
        if (!fxOff(simple::Opt::Impacts)) PlayerObject::playBumpEffect(gameObjectType, gameObject);
    }

#ifndef GEODE_IS_IOS
    void playSpawnEffect() {
        if (!fxOff(simple::Opt::Spawn)) PlayerObject::playSpawnEffect();
    }

    void createFadeOutDartStreak() {
        if (!fxOff(simple::Opt::WaveTrail)) PlayerObject::createFadeOutDartStreak();
    }

    void fadeOutStreak2(float fadeDuration) {
        if (!fxOff(simple::Opt::FadeTrail)) PlayerObject::fadeOutStreak2(fadeDuration);
    }

    void playDynamicSpiderRun() {
        if (!ghostEffect()) PlayerObject::playDynamicSpiderRun();
    }

    void animatePlatformerJump(float jumpScale) {
        if (!ghostEffect()) PlayerObject::animatePlatformerJump(jumpScale);
    }

    void runBallRotation(float speedValue) {
        if (!ghostEffect()) PlayerObject::runBallRotation(speedValue);
    }

    void runBallRotation2() {
        if (!ghostEffect()) PlayerObject::runBallRotation2();
    }

    void runNormalRotation(bool isNotNormalMode, float speedValue) {
        if (!ghostEffect()) PlayerObject::runNormalRotation(isNotNormalMode, speedValue);
    }
#endif

    void toggleGhostEffect(GhostType ghostType) {
        if (!ghostEffect()) PlayerObject::toggleGhostEffect(ghostType);
    }

    void activateStreak() {
        if (!ghostEffect()) PlayerObject::activateStreak();
    }

    void playSpiderDashEffect(CCPoint fromPoint, CCPoint toPoint) {
        if (state.isSimulating || simple::active(simple::Opt::Impacts)) {
            return;
        }
        PlayerObject::playSpiderDashEffect(fromPoint, toPoint);
    }

    void playDeathEffect() {
        if (state.isSimulating || isGhost(this)) {
            return;
        }
        PlayerObject::playDeathEffect();
    }

    void playerDestroyed(bool suppressEffects) {
        if (state.isSimulating || isGhost(this)) {
            if (state.isSimulating) {
                state.hasGhostDied = true;
            }
            return;
        }
        PlayerObject::playerDestroyed(suppressEffects);
    }

#ifndef GEODE_IS_IOS
    void playCompleteEffect(bool suppressEffects, bool isInstant) {
        if (!ghostEffect()) PlayerObject::playCompleteEffect(suppressEffects, isInstant);
    }
#endif

    void ringJump(RingObject* ringObject, bool skipCollisionCheck) {
        if (state.isSimulating) {
            if (!state.smartEnabled || !isGhost(this)) {
                return;
            }
            if (state.inOrbBoost) {
                if (!state.orbBoostAllowed || state.boostedOrbs.contains(ringObject)) {
                    return;
                }
                state.boostedOrbs.insert(ringObject);
            }
            snapshotObject(ringObject);

            double verticalVelocity = m_yVelocity;
            bool isUpsideDown = m_isUpsideDown;
            bool isDashing = m_isDashing;
            PlayerObject::ringJump(ringObject, skipCollisionCheck);
            if (m_yVelocity != verticalVelocity || m_isUpsideDown != isUpsideDown || m_isDashing != isDashing) {
                state.usedOrbs.insert(ringObject);
                if (state.orbUseTick < 0) {
                    state.orbUseTick = state.simulationTick;
                }

                bool const isFirstPlayer = this == state.ghostPlayer1;
                bool const isHeld = isFirstPlayer ? state.isHeld1 : state.isHeld2;
                if (isHeld && state.simulationTick >= state.inputTickIndex && !state.pressOrbRingObject) {
                    state.pressOrbRingObject = ringObject;
                }
            }
            return;
        }
        PlayerObject::ringJump(ringObject, skipCollisionCheck);
    }

    void startDashing(DashRingObject* dashRing) {
        if (state.isSimulating && isGhost(this)) {
            if (state.inOrbBoost) {
                if (!state.orbBoostAllowed || state.boostedOrbs.contains(dashRing)) {
                    return;
                }
                state.boostedOrbs.insert(dashRing);
            }
            state.usedOrbs.insert(dashRing);
            if (state.orbUseTick < 0) {
                state.orbUseTick = state.simulationTick;
            }
            bool const isFirstPlayer = this == state.ghostPlayer1;
            bool const isHeld = isFirstPlayer ? state.isHeld1 : state.isHeld2;
            if (isHeld && state.simulationTick >= state.inputTickIndex && !state.pressOrbRingObject) {
                state.pressOrbRingObject = dashRing;
            }
        }
        PlayerObject::startDashing(dashRing);
    }
};

class $modify(BufBaseGameLayer, GJBaseGameLayer) {
    static void onModify(auto& self) {
        (void)self.setHookPriority("GJBaseGameLayer::canBeActivatedByPlayer", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::handleButton", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::collisionCheckObjects", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::playerTouchedRing", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::flipGravity", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::gameEventTriggered", MOD_HOOK_PRIORITY);
        (void)self.setHookPriority("GJBaseGameLayer::playerWillSwitchMode", MOD_HOOK_PRIORITY);
    }

    bool canBeActivatedByPlayer(PlayerObject* playerObject, EffectGameObject* effectObject) {
        if (state.isSimulating) {
            if (!state.smartEnabled || !isGhost(playerObject) || !effectObject) {
                return false;
            }

            if (typeinfo_cast<RingObject*>(effectObject)) {
                if (state.usedOrbs.contains(effectObject)) {
                    return false;
                }
                snapshotObject(effectObject);
                return true;
            }
            if (state.simulationUsedObjects.contains(effectObject)) {
                return false;
            }
            snapshotObject(effectObject);
            return true;
        }
        return GJBaseGameLayer::canBeActivatedByPlayer(playerObject, effectObject);
    }

    void collisionCheckObjects(PlayerObject* playerObject, GameObjectList* gameObjects, int gameObjectCount, float deltaTime) {
        if (!state.isSimulating) {
            GJBaseGameLayer::collisionCheckObjects(playerObject, gameObjects, gameObjectCount, deltaTime);
            return;
        }
        static GameObjectList relevantObjects;
        relevantObjects.clear();
        if (static_cast<int>(relevantObjects.capacity()) < gameObjectCount) {
            relevantObjects.reserve(gameObjectCount);
        }

        uint64_t keptTypesMask = state.smartEnabled ? (COLLIDING_OBJECT_TYPES | INTERACTABLE_OBJECT_TYPES) : COLLIDING_OBJECT_TYPES;
        bool hasRectangle = false;
        CCRect ghostRectangle;
        auto& objectList = *gameObjects;
        for (int index = 0; index < gameObjectCount; ++index) {
            auto* gameObject = objectList[index];
            if (!gameObject) {
                continue;
            }
            auto objectType = static_cast<unsigned>(gameObject->m_objectType);
            uint64_t typeBitMask = objectType < 64 ? (1ull << objectType) : 0;
            if (keptTypesMask & typeBitMask) {

                if (!state.simulationDisabledObjects.empty() && state.simulationDisabledObjects.contains(gameObject)) {
                    continue;
                }
                if (state.hasRealRectangle && (typeBitMask & HAZARD_OBJECT_TYPES)) {
                    if (!state.harmlessObjects.empty() && state.harmlessObjects.contains(gameObject)) {
                        if (!hasRectangle) {
                            ghostRectangle = playerObject->getObjectRect();
                            hasRectangle = true;
                        }
                        if (objectTouchesRect(gameObject, ghostRectangle)) {
                            continue;
                        }
                    }
                    if (state.simulationTick <= 1) {
                        if (objectTouchesRect(gameObject, state.realRectanglePlayer1) || objectTouchesRect(gameObject, state.realRectanglePlayer2)) {
                            state.harmlessObjects.insert(gameObject);
                            continue;
                        }
                    }
                }
                relevantObjects.push_back(gameObject);
                continue;
            }
            if (!state.smartEnabled) {
                continue;
            }
            bool isStopPortal = (MODE_PORTAL_OBJECT_TYPES & typeBitMask) != 0;
            bool isSizePortal = (SIZE_PORTAL_OBJECT_TYPES & typeBitMask) != 0;
            float speedValue = (isStopPortal || isSizePortal) ? 0.f : speedPortalValue(gameObject->m_objectID);
            if (!isStopPortal && !isSizePortal && speedValue <= 0.f) {
                continue;
            }
            if (!hasRectangle) {
                ghostRectangle = playerObject->getObjectRect();
                hasRectangle = true;
            }
            if (ghostRectangle.intersectsRect(gameObject->getObjectRect())) {
                if (isStopPortal) {
                    state.hasGhostHitPortal = true;
                }
                else if (isSizePortal) {
                    bool isMini = gameObject->m_objectType == GameObjectType::MiniSizePortal;
                    if ((playerObject->m_vehicleSize < 1.f) != isMini) {
                        playerObject->togglePlayerScale(isMini, true);
                    }
                }
                else {
                    playerObject->m_playerSpeed = speedValue;
                }
            }
        }
        GJBaseGameLayer::collisionCheckObjects(playerObject, &relevantObjects, static_cast<int>(relevantObjects.size()), deltaTime);
    }

    void handleButton(bool isDown, int buttonId, bool isFirstPlayer) {
        if (g_spamSending) {
            GJBaseGameLayer::handleButton(isDown, buttonId, isFirstPlayer);
            return;
        }
        if (!state.isSimulating && buttonId == 1 && !state.isInjecting) {
            auto* spamPlay = PlayLayer::get();
            if (spamPlay && static_cast<GJBaseGameLayer*>(spamPlay) == this && spamTakeOver(this, spamPlay, isDown, isFirstPlayer)) {
                return;
            }
            auto* player1 = this->m_player1;
            recordRealInput(isDown, player1);
            bool isHeld = intercept(this, isDown, isFirstPlayer);
            sweepGhostLayer();
            if (isHeld) {
                return;
            }
        }
        GJBaseGameLayer::handleButton(isDown, buttonId, isFirstPlayer);
    }

    void playerTouchedRing(PlayerObject* playerObject, RingObject* ringObject) {
        if (state.isSimulating) {
            if (!state.smartEnabled || !isGhost(playerObject)) {
                return;
            }
            snapshotObject(ringObject);
            state.hasTouchedOrb = true;
            if (state.firstOrbTouchTick < 0) {
                state.firstOrbTouchTick = state.simulationTick;
                state.firstOrbRingObject = ringObject;
                state.firstOrbPlayerObject = playerObject;
                state.orbTouchDistanceSquared = orbDistanceSq(playerObject, ringObject);
                state.orbCloseSampleTick = state.simulationTick;
                state.orbCloseDistanceSquared = state.orbTouchDistanceSquared;
            }

            bool const isFirstPlayer = playerObject == state.ghostPlayer1;
            bool const isHeld = isFirstPlayer ? state.isHeld1 : state.isHeld2;
            if (isHeld && state.simulationTick >= state.inputTickIndex && !state.pressOrbRingObject) {
                state.pressOrbRingObject = ringObject;
            }

            if (state.isProbing) {
                bool isKnown = false;
                for (auto const& existingProbe : state.probeOrbCandidates) {
                    if (existingProbe.ringObject == ringObject) {
                        isKnown = true;
                        break;
                    }
                }
                if (!isKnown) {
                    float touchDistanceSquared = orbDistanceSq(playerObject, ringObject);
                    ProbeOrb newProbe;
                    newProbe.ringObject = ringObject;
                    newProbe.playerObject = playerObject;
                    newProbe.touchDistanceSquared = touchDistanceSquared;
                    newProbe.closeDistanceSquared = touchDistanceSquared;
                    newProbe.touchSampleTick = state.simulationTick;
                    newProbe.closeSampleTick = state.simulationTick;
                    state.probeOrbCandidates.push_back(newProbe);
                }
            }
        }
        GJBaseGameLayer::playerTouchedRing(playerObject, ringObject);
    }

    void flipGravity(PlayerObject* playerObject, bool shouldFlip, bool suppressEffects) {
        if (state.isSimulating) {
            if (state.smartEnabled && isGhost(playerObject)) {
                playerObject->flipGravity(shouldFlip, true);
            }
            return;
        }
        GJBaseGameLayer::flipGravity(playerObject, shouldFlip, suppressEffects);
    }

    void gameEventTriggered(GJGameEvent gameEvent, int materialId, int playerId) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::gameEventTriggered(gameEvent, materialId, playerId);
    }

    void toggleGroupTriggered(int groupId, bool shouldActivate, GameIntList const& remapKeyVector, int triggerId, int controlId) {
        if (state.isSimulating) {

            if (!shouldActivate) {
                if (auto* gameObjects = this->getGroup(groupId)) {
                    for (auto* gameObject : CCArrayExt<GameObject*>(gameObjects)) {
                        state.simulationDisabledObjects.insert(gameObject);
                    }
                }
            }
            return;
        }
        GJBaseGameLayer::toggleGroupTriggered(groupId, shouldActivate, remapKeyVector, triggerId, controlId);
    }

    void spawnGroup(int groupId, bool isOrdered, double delaySeconds, GameIntList const& remapKeyVector, int triggerId, int controlId) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::spawnGroup(groupId, isOrdered, delaySeconds, remapKeyVector, triggerId, controlId);
    }

    void toggleGroup(int groupId, bool shouldActivate) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::toggleGroup(groupId, shouldActivate);
    }

    void pickupItem(EffectGameObject* effectObject) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::pickupItem(effectObject);
    }

    void updateCounters(int counterItemId, int counterValue) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::updateCounters(counterItemId, counterValue);
    }

    void activateItemEditTrigger(ItemTriggerGameObject* itemTrigger) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::activateItemEditTrigger(itemTrigger);
    }

    void activateItemCompareTrigger(ItemTriggerGameObject* itemTrigger, GameIntList const& remapKeyVector) {
        if (state.isSimulating) {
            return;
        }
        GJBaseGameLayer::activateItemCompareTrigger(itemTrigger, remapKeyVector);
    }

    void playerWillSwitchMode(PlayerObject* playerObject, GameObject* gameObject) {
        if (state.isSimulating) {
            state.hasGhostHitPortal = true;
            return;
        }
        GJBaseGameLayer::playerWillSwitchMode(playerObject, gameObject);
    }
};
