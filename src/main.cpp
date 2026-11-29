// Frame Count - a Geode mod for Geometry Dash
// Shows a frame counter while you play and adds a "Count" button to the pause menu.

#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

#include <cstdio>
#include <string>

using namespace geode::prelude;

// ---------------------------------------------------------------------------
// Stats for the level you're currently playing
// ---------------------------------------------------------------------------
struct CountStats {
    int frames = 0;       // frames in the current attempt
    int best = 0;         // most frames reached in a single attempt
    long long total = 0;  // every frame played since you opened the level
    int attempts = 1;     // attempts since you opened the level
    float seconds = 0.f;  // time in the current attempt
};

static CountStats g_stats;

static std::string formatSeconds(float s) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%.2f", s);
    return buf;
}

// ---------------------------------------------------------------------------
// In-game counter
// ---------------------------------------------------------------------------
class $modify(FCPlayLayer, PlayLayer) {
    struct Fields {
        CCLabelBMFont* label = nullptr;
    };

    // Builds the label the first time the level updates. (PlayLayer::init changes
    // between GD versions, so this avoids hooking it and builds on any version.)
    void ensureLabel() {
        if (m_fields->label) return;

        g_stats = CountStats{};

        auto label = CCLabelBMFont::create("Frame 0", "bigFont.fnt");
        label->setID("frame-counter-label"_spr);
        this->addChild(label, 9999);
        m_fields->label = label;

        this->placeLabel();
        this->refreshLabel();
    }

    // Reads the settings and puts the label in the chosen corner.
    void placeLabel() {
        auto label = m_fields->label;
        if (!label) return;

        auto mod = Mod::get();
        auto win = CCDirector::sharedDirector()->getWinSize();
        auto corner = mod->getSettingValue<std::string>("position");
        float scale = static_cast<float>(mod->getSettingValue<double>("scale"));
        auto opacity = mod->getSettingValue<int64_t>("opacity");
        if (opacity < 0) opacity = 0;
        if (opacity > 255) opacity = 255;

        constexpr float pad = 5.f;
        label->setScale(scale);
        label->setOpacity(static_cast<GLubyte>(opacity));

        if (corner == "Top Left") {
            label->setAnchorPoint({ 0.f, 1.f });
            label->setPosition({ pad, win.height - pad });
        } else if (corner == "Top Right") {
            label->setAnchorPoint({ 1.f, 1.f });
            label->setPosition({ win.width - pad, win.height - pad });
        } else if (corner == "Bottom Right") {
            label->setAnchorPoint({ 1.f, 0.f });
            label->setPosition({ win.width - pad, pad });
        } else {
            label->setAnchorPoint({ 0.f, 0.f });
            label->setPosition({ pad, pad });
        }

        label->setVisible(mod->getSettingValue<bool>("show-counter"));
    }

    void refreshLabel() {
        auto label = m_fields->label;
        if (!label || !label->isVisible()) return;

        std::string text = "Frame " + std::to_string(g_stats.frames);
        if (Mod::get()->getSettingValue<bool>("show-time")) {
            text += "  " + formatSeconds(g_stats.seconds) + "s";
        }
        label->setString(text.c_str());
    }

    // Runs once per rendered frame while the level is playing (not while paused).
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        this->ensureLabel();

        // Stop counting once you die or finish the level.
        if (!m_player1 || m_player1->m_isDead || m_levelEndAnimationStarted) return;

        g_stats.frames++;
        g_stats.total++;
        g_stats.seconds += dt;
        if (g_stats.frames > g_stats.best) g_stats.best = g_stats.frames;

        this->refreshLabel();
    }

    // New attempt: counter goes back to 0.
    void resetLevel() {
        bool playedThisAttempt = g_stats.frames > 0;
        PlayLayer::resetLevel();

        if (playedThisAttempt) g_stats.attempts++;
        g_stats.frames = 0;
        g_stats.seconds = 0.f;
        this->refreshLabel();
    }
};

// ---------------------------------------------------------------------------
// "Count" popup buttons
// ---------------------------------------------------------------------------
class CountPopupDelegate : public FLAlertLayerProtocol {
public:
    void FLAlert_Clicked(FLAlertLayer*, bool btn2) override {
        if (!btn2) return; // "OK" just closes it
        // "Reset" clears the session stats (the live counter keeps going).
        g_stats.best = g_stats.frames;
        g_stats.total = g_stats.frames;
        g_stats.attempts = 1;
    }
};

static CountPopupDelegate g_popupDelegate;

// ---------------------------------------------------------------------------
// Pause menu button
// ---------------------------------------------------------------------------
class $modify(FCPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        auto sprite = ButtonSprite::create("Count");
        sprite->setScale(0.6f);

        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(FCPauseLayer::onCount)
        );
        button->setID("count-button"_spr);

        if (auto menu = this->getChildByID("right-button-menu")) {
            menu->addChild(button);
            menu->updateLayout();
        } else {
            // Fallback if the pause menu layout is different: own menu, top left.
            auto win = CCDirector::sharedDirector()->getWinSize();
            auto menu = CCMenu::create();
            menu->setID("count-menu"_spr);
            menu->setPosition({ 45.f, win.height - 25.f });
            menu->addChild(button);
            this->addChild(menu, 10);
        }
    }

    void onCount(CCObject*) {
        float avgFps = g_stats.seconds > 0.f ? g_stats.frames / g_stats.seconds : 0.f;
        char fpsBuf[32];
        std::snprintf(fpsBuf, sizeof(fpsBuf), "%.0f", avgFps);

        std::string desc =
            "Frame: <cy>" + std::to_string(g_stats.frames) + "</c>\n" +
            "Time: <cg>" + formatSeconds(g_stats.seconds) + "s</c>\n" +
            "Average FPS: <cl>" + std::string(fpsBuf) + "</c>\n" +
            "Best attempt: <co>" + std::to_string(g_stats.best) + "</c> frames\n" +
            "Total: <cp>" + std::to_string(g_stats.total) + "</c> frames over " +
            std::to_string(g_stats.attempts) + " attempt(s)";

        FLAlertLayer::create(&g_popupDelegate, "Count", desc, "OK", "Reset")->show();
    }

    // Re-apply settings when you resume, in case you changed them while paused.
    void onResume(CCObject* sender) {
        PauseLayer::onResume(sender);
        if (auto pl = PlayLayer::get()) {
            auto fc = static_cast<FCPlayLayer*>(pl);
            fc->placeLabel();
            fc->refreshLabel();
        }
    }
};
