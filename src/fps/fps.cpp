#include "fps.hpp"

#include <Geode/modify/CCNode.hpp>
#include <Geode/cocos/misc_nodes/CCRenderTexture.h>
#include <Geode/cocos/platform/CCGL.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

using namespace geode::prelude;

namespace afterflow::fps {

namespace {

constexpr char const* KEY_RESOLUTION = "fps-resolution";
constexpr char const* KEY_FILTER = "fps-filter";
constexpr char const* KEY_MSAA = "fps-msaa";
constexpr int MSAA_SAMPLES = 4;
constexpr GLuint DEPTH_STENCIL_FORMAT = 0x88F0;
constexpr double RESUME_GAP_SECONDS = 0.25;
constexpr double STALL_SECONDS = 1.0;
constexpr int WARMUP_FRAMES = 30;
constexpr int ERROR_CHECK_INTERVAL = 16;
constexpr int ERROR_STREAK_LIMIT = 3;
constexpr int64_t MSAA_MAX_PIXELS = 3840LL * 2160LL;
void (*g_sink)(std::string const&) = nullptr;

char const* const QUAD_VERTEX =
    "attribute vec4 a_position;\n"
    "attribute vec2 a_texCoord;\n"
    "varying vec2 v_uv;\n"
    "void main() { gl_Position = vec4(a_position.xy, 0.0, 1.0); v_uv = a_texCoord; }\n";

char const* const QUAD_FRAGMENT =
    "#ifdef GL_ES\nprecision mediump float;\n#endif\n"
    "varying vec2 v_uv;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "void main() { gl_FragColor = vec4(texture2D(u_texture, v_uv).rgb, u_alpha); }\n";

struct State {
    CCRenderTexture* target = nullptr;
    int width = 0;
    int height = 0;
    GLuint program = 0;
    GLint uniformTexture = -1;
    GLint uniformAlpha = -1;
    int smooth = -1;
    bool programFailed = false;
    CCNode* hidden = nullptr;
    bool drawing = false;
    GLint targetFbo = 0;
    bool msaaActive = false;
    bool msaaBroken = false;
    GLuint msaaFbo = 0;
    GLuint msaaColor = 0;
    GLuint msaaDepth = 0;
    int msaaWidth = 0;
    int msaaHeight = 0;
    int suspended = 0;
    std::chrono::steady_clock::time_point drawStart;
    bool seenFrame = false;
    std::chrono::steady_clock::time_point lastBegin;
    GLint viewport[4] = { 0, 0, 0, 0 };
    GLint screenFbo = 0;
    int warmup = 0;
    int errorStreak = 0;
    int failures = 0;
    uint32_t frames = 0;
    std::chrono::steady_clock::time_point disabledUntil;
    bool engaged = false;
};

State g;

template <class... Args>
void note(fmt::format_string<Args...> format, Args&&... arguments) {
    auto message = fmt::format("fps: {}", fmt::format(format, std::forward<Args>(arguments)...));
    log::info("{}", message);
    if (g_sink) {
        g_sink(message);
    }
}

template <class... Args>
void noteWarn(fmt::format_string<Args...> format, Args&&... arguments) {
    auto message = fmt::format("fps: {}", fmt::format(format, std::forward<Args>(arguments)...));
    log::warn("{}", message);
    if (g_sink) {
        g_sink(message);
    }
}

GLenum drainErrors() {
    GLenum first = GL_NO_ERROR;
    for (int index = 0; index < 8; ++index) {
        GLenum const error = glGetError();
        if (error == GL_NO_ERROR) {
            break;
        }
        if (first == GL_NO_ERROR) {
            first = error;
        }
    }
    return first;
}

GLuint compileShader(GLenum type, char const* source) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char message[1024] = {};
        glGetShaderInfoLog(shader, sizeof(message) - 1, nullptr, message);
        log::error("fps: shader failed to compile: {}", message);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

bool ensureProgram() {
    if (g.program && glIsProgram(g.program)) {
        return true;
    }
    g.program = 0;
    g.uniformTexture = -1;
    g.uniformAlpha = -1;
    if (g.programFailed) {
        return false;
    }
    GLuint vs = compileShader(GL_VERTEX_SHADER, QUAD_VERTEX);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, QUAD_FRAGMENT);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        g.programFailed = true;
        return false;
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
        char message[1024] = {};
        glGetProgramInfoLog(program, sizeof(message) - 1, nullptr, message);
        log::error("fps: program failed to link: {}", message);
        glDeleteProgram(program);
        g.programFailed = true;
        return false;
    }
    g.program = program;
    g.uniformTexture = glGetUniformLocation(program, "u_texture");
    g.uniformAlpha = glGetUniformLocation(program, "u_alpha");
    return true;
}

bool gameplayActive(CCNode* scene) {
    auto* play = PlayLayer::get();
    if (!play || play->getParent() != scene) {
        return false;
    }
    if (auto* children = scene->getChildren()) {
        for (auto* child : CCArrayExt<CCNode*>(children)) {
            if (child && (typeinfo_cast<PauseLayer*>(child) || typeinfo_cast<LoadingLayer*>(child))) {
                return false;
            }
        }
    }
    return true;
}

bool targetAlive() {
    return g.target && g.target->getSprite() && g.target->getSprite()->getTexture()
        && glIsTexture(g.target->getSprite()->getTexture()->getName());
}

#ifdef GEODE_IS_WINDOWS

bool msaaCapable() {
    return glGenFramebuffers && glGenRenderbuffers && glRenderbufferStorageMultisample
        && glBlitFramebuffer && glFramebufferRenderbuffer && glCheckFramebufferStatus;
}

void releaseMsaa() {
    if (g.msaaFbo) glDeleteFramebuffers(1, &g.msaaFbo);
    if (g.msaaColor) glDeleteRenderbuffers(1, &g.msaaColor);
    if (g.msaaDepth) glDeleteRenderbuffers(1, &g.msaaDepth);
    g.msaaFbo = 0;
    g.msaaColor = 0;
    g.msaaDepth = 0;
    g.msaaWidth = 0;
    g.msaaHeight = 0;
}

bool ensureMsaa(int width, int height) {
    if (g.msaaFbo && g.msaaWidth == width && g.msaaHeight == height && glIsFramebuffer(g.msaaFbo)) {
        return true;
    }
    releaseMsaa();
    GLint maxSamples = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    if (maxSamples < MSAA_SAMPLES || static_cast<int64_t>(width) * height > MSAA_MAX_PIXELS) {
        noteWarn("msaa not available at {}x{} (max samples {})", width, height, static_cast<int>(maxSamples));
        g.msaaBroken = true;
        return false;
    }
    GLint previousFbo = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
    glGenFramebuffers(1, &g.msaaFbo);
    glGenRenderbuffers(1, &g.msaaColor);
    glGenRenderbuffers(1, &g.msaaDepth);
    drainErrors();
    glBindRenderbuffer(GL_RENDERBUFFER, g.msaaColor);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, MSAA_SAMPLES, GL_RGBA8, width, height);
    glBindRenderbuffer(GL_RENDERBUFFER, g.msaaDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, MSAA_SAMPLES, GL_DEPTH24_STENCIL8, width, height);
    GLenum const storageError = drainErrors();
    glBindFramebuffer(GL_FRAMEBUFFER, g.msaaFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, g.msaaColor);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, g.msaaDepth);
    bool const complete = storageError == GL_NO_ERROR && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFbo));
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    if (!complete) {
        noteWarn("msaa buffer failed at {}x{} (gl error {}), msaa disabled", width, height, static_cast<int>(storageError));
        releaseMsaa();
        g.msaaBroken = true;
        return false;
    }
    g.msaaWidth = width;
    g.msaaHeight = height;
    return true;
}

#else

bool msaaCapable() { return false; }
void releaseMsaa() {}
bool ensureMsaa(int, int) { return false; }

#endif

void releaseTarget() {
    if (g.target) {
        g.target->release();
        g.target = nullptr;
    }
    g.width = 0;
    g.height = 0;
    g.smooth = -1;
    releaseMsaa();
}

void restoreScreenState() {
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(g.screenFbo));
    if (g.viewport[2] > 0 && g.viewport[3] > 0) {
        glViewport(g.viewport[0], g.viewport[1], g.viewport[2], g.viewport[3]);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
}

void forgetProgram() {
    g.program = 0;
    g.uniformTexture = -1;
    g.uniformAlpha = -1;
    g.programFailed = false;
    g.smooth = -1;
    ccGLInvalidateStateCache();
}

bool backOff(char const* reason, std::chrono::steady_clock::time_point now) {
    ++g.failures;
    int const seconds = std::min(60, 1 << std::min(g.failures, 6));
    noteWarn("{}, drawing normally for {}s (failure {})", reason, seconds, g.failures);
    releaseTarget();
    forgetProgram();
    g.errorStreak = 0;
    g.warmup = 0;
    g.engaged = false;
    g.disabledUntil = now + std::chrono::seconds(seconds);
    return false;
}

void drawTarget(float alpha, bool smooth) {
    auto* texture = g.target->getSprite()->getTexture();
    int const wantSmooth = smooth ? 1 : 0;
    if (g.smooth != wantSmooth) {
        if (smooth) {
            texture->setAntiAliasTexParameters();
        }
        else {
            texture->setAliasTexParameters();
        }
        g.smooth = wantSmooth;
    }
    ccGLUseProgram(g.program);
    glUniform1i(g.uniformTexture, 0);
    glUniform1f(g.uniformAlpha, alpha);
    ccGLBindTexture2D(texture->getName());
    if (alpha >= 1.f) {
        ccGLBlendFunc(GL_ONE, GL_ZERO);
    }
    else {
        ccGLBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    }
    ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position | kCCVertexAttribFlag_TexCoords);
    GLfloat const quad[8] = { -1.f, -1.f, 1.f, -1.f, -1.f, 1.f, 1.f, 1.f };
    auto const content = texture->getContentSizeInPixels();
    float const wide = std::max(1.f, static_cast<float>(texture->getPixelsWide()));
    float const high = std::max(1.f, static_cast<float>(texture->getPixelsHigh()));
    float const u = std::clamp(content.width / wide, 0.f, 1.f);
    float const v = std::clamp(content.height / high, 0.f, 1.f);
    GLfloat const uvs[8] = { 0.f, 0.f, u, 0.f, 0.f, v, u, v };
    glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, quad);
    glVertexAttribPointer(kCCVertexAttrib_TexCoords, 2, GL_FLOAT, GL_FALSE, 0, uvs);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

}

int resolution() {
    int64_t const value = Mod::get()->getSettingValue<int64_t>(KEY_RESOLUTION);
    return std::clamp(static_cast<int>(value), RESOLUTION_MIN, RESOLUTION_MAX);
}

void setResolution(int percent) {
    Mod::get()->setSettingValue<int64_t>(KEY_RESOLUTION, std::clamp(percent, RESOLUTION_MIN, RESOLUTION_MAX));
}

Filter filter() {
    auto const value = Mod::get()->getSettingValue<std::string>(KEY_FILTER);
    if (value == "pixelated") {
        return Filter::Pixelated;
    }
    if (value == "mixed") {
        return Filter::Mixed;
    }
    return Filter::Blurry;
}

char const* filterName(Filter value) {
    switch (value) {
        case Filter::Pixelated: return "pixelated";
        case Filter::Mixed: return "mixed";
        default: return "blurry";
    }
}

void setFilter(Filter value) {
    Mod::get()->setSettingValue<std::string>(KEY_FILTER, filterName(value));
}

bool msaaSupported() {
#ifdef GEODE_IS_WINDOWS
    return !g.msaaBroken;
#else
    return false;
#endif
}

bool msaa() {
    return msaaSupported() && Mod::get()->getSettingValue<bool>(KEY_MSAA);
}

void setMsaa(bool enabled) {
    Mod::get()->setSettingValue<bool>(KEY_MSAA, enabled);
}

void setLogSink(void (*sink)(std::string const&)) {
    g_sink = sink;
}

void suspend(bool enabled) {
    if (enabled) {
        ++g.suspended;
    }
    else if (g.suspended > 0) {
        --g.suspended;
    }
}

bool begin(CCNode* scene) {
    if (!scene || g.suspended > 0) {
        return false;
    }
    auto const now = std::chrono::steady_clock::now();
    if (!g.drawing && now < g.disabledUntil) {
        return false;
    }
    if (!g.drawing && !gameplayActive(scene)) {
        if (g.target) {
            releaseTarget();
        }
        if (g.engaged) {
            note("left gameplay, offscreen target released");
            restoreScreenState();
            g.engaged = false;
        }
        g.seenFrame = false;
        g.warmup = 0;
        return false;
    }
    if (g.drawing) {
        noteWarn("previous frame never finished, restoring the screen");
        g.drawing = false;
        restoreScreenState();
        if (g.hidden) {
            g.hidden->setVisible(true);
            g.hidden = nullptr;
        }
        releaseTarget();
        forgetProgram();
        g.warmup = 0;
        return false;
    }
    if (g.seenFrame) {
        double const gap = std::chrono::duration<double>(now - g.lastBegin).count();
        if (gap > STALL_SECONDS) {
            note("frame stall of {:.2f}s, rebuilding offscreen target", gap);
            releaseTarget();
            forgetProgram();
            g.warmup = 0;
            g.lastBegin = now;
            return false;
        }
        if (gap > RESUME_GAP_SECONDS) {
            g.smooth = -1;
            ccGLInvalidateStateCache();
            if (g.target && !targetAlive()) {
                releaseTarget();
            }
        }
    }
    g.seenFrame = true;
    g.lastBegin = now;
    if (g.warmup < WARMUP_FRAMES) {
        if (g.warmup == 0) {
            note("gameplay detected, waiting {} frames before offscreen render", WARMUP_FRAMES);
        }
        ++g.warmup;
        return false;
    }
    int const percent = resolution();
    bool const wantMsaa = msaa();
    if (percent >= RESOLUTION_MAX && !wantMsaa) {
        if (g.target) {
            releaseTarget();
        }
        return false;
    }
    auto* director = CCDirector::sharedDirector();
    auto* view = CCEGLView::get();
    if (!director || !view || !ensureProgram()) {
        return false;
    }
    CCSize frame = view->getFrameSize();
    if (frame.width < 1.f || frame.height < 1.f) {
        frame = director->getWinSizeInPixels();
    }
    float const contentScale = std::max(director->getContentScaleFactor(), 1.f);
    float const ratio = static_cast<float>(percent) / 100.f;
    int const pointsWidth = std::max(1, static_cast<int>(std::lround(frame.width * ratio / contentScale)));
    int const pointsHeight = std::max(1, static_cast<int>(std::lround(frame.height * ratio / contentScale)));

    if (g.target && (g.width != pointsWidth || g.height != pointsHeight || !targetAlive())) {
        releaseTarget();
    }
    if (!g.target) {
        drainErrors();
        auto* created = CCRenderTexture::create(pointsWidth, pointsHeight, kCCTexture2DPixelFormat_RGBA8888, DEPTH_STENCIL_FORMAT);
        GLenum const createError = drainErrors();
        if (!created || createError != GL_NO_ERROR) {
            noteWarn("could not create {}x{} target (gl error {})", pointsWidth, pointsHeight, static_cast<int>(createError));
            return backOff("target creation failed", now);
        }
        created->retain();
        g.target = created;
        g.width = pointsWidth;
        g.height = pointsHeight;
        note("offscreen target created {}x{} at {}%{}", pointsWidth, pointsHeight, percent, wantMsaa ? " with msaa" : "");
    }

    auto* texture = g.target->getSprite()->getTexture();
    g.msaaActive = wantMsaa && msaaCapable() && ensureMsaa(
        static_cast<int>(texture->getPixelsWide()),
        static_cast<int>(texture->getPixelsHigh())
    );

    glGetIntegerv(GL_VIEWPORT, g.viewport);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g.screenFbo);
    g.target->beginWithClear(0.f, 0.f, 0.f, 1.f);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g.target->end();
        restoreScreenState();
        return backOff("framebuffer incomplete", now);
    }
    g.engaged = true;
    director->setProjection(director->getProjection());
    {
        auto const pixels = texture->getContentSizeInPixels();
        glViewport(0, 0, static_cast<GLsizei>(pixels.width), static_cast<GLsizei>(pixels.height));
    }
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g.targetFbo);
#ifdef GEODE_IS_WINDOWS
    if (g.msaaActive) {
        glBindFramebuffer(GL_FRAMEBUFFER, g.msaaFbo);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
    else
#endif
    {
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

    g.hidden = scene->getChildByTag(OVERLAY_TAG);
    if (g.hidden && g.hidden->isVisible()) {
        g.hidden->setVisible(false);
    }
    else {
        g.hidden = nullptr;
    }
    g.drawing = true;
    g.drawStart = now;
    return true;
}

void finish(CCNode* scene) {
    if (!g.drawing) {
        return;
    }
    g.drawing = false;
#ifdef GEODE_IS_WINDOWS
    if (g.msaaActive) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, g.msaaFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(g.targetFbo));
        glBlitFramebuffer(0, 0, g.msaaWidth, g.msaaHeight, 0, 0, g.msaaWidth, g.msaaHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(g.targetFbo));
    }
#endif
    g.target->end();
    restoreScreenState();

    bool const full = resolution() >= RESOLUTION_MAX;
    switch (full ? Filter::Pixelated : filter()) {
        case Filter::Pixelated:
            drawTarget(1.f, false);
            break;
        case Filter::Mixed:
            drawTarget(1.f, false);
            drawTarget(0.5f, true);
            break;
        default:
            drawTarget(1.f, true);
            break;
    }

    if (g.hidden) {
        g.hidden->setVisible(true);
        g.hidden->visit();
        g.hidden = nullptr;
    }

    if ((++g.frames % ERROR_CHECK_INTERVAL) == 0) {
        GLenum const error = drainErrors();
        if (error != GL_NO_ERROR) {
            ++g.errorStreak;
            noteWarn("gl error {} while drawing the target ({}/{})", static_cast<int>(error), g.errorStreak, ERROR_STREAK_LIMIT);
            if (g.errorStreak >= ERROR_STREAK_LIMIT) {
                backOff("repeated gl errors", std::chrono::steady_clock::now());
            }
        }
        else {
            g.errorStreak = 0;
        }
    }
}

}

class $modify(FpsNode, CCNode) {
    void visit() {
        auto* director = CCDirector::sharedDirector();
        if (!director || static_cast<CCNode*>(this) != static_cast<CCNode*>(director->getRunningScene())) {
            CCNode::visit();
            return;
        }
        static bool nested = false;
        if (nested) {
            CCNode::visit();
            return;
        }
        nested = true;
        bool const drawn = afterflow::fps::begin(this);
        CCNode::visit();
        if (drawn) {
            afterflow::fps::finish(this);
        }
        nested = false;
    }
};
