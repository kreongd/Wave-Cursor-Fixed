#include <Geode/Geode.hpp>
#include <Geode/modify/GJGarageLayer.hpp>
#include <Geode/modify/CharacterColorPage.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <string>

using namespace geode::prelude;

#ifdef GEODE_IS_MACOS
#include <CoreGraphics/CoreGraphics.h>

extern "C" void platformHideCursorNS();
extern "C" void platformShowCursorNS();
#endif

void createCursorNodes();
void refreshTrail();
static bool g_drawCursor = false;

#ifdef GEODE_IS_MACOS
void onAppBecameActive() {
    createCursorNodes();
    platformShowCursorNS();
    if (!Mod::get()->getSettingValue<bool>("show-cursor")) {
        platformHideCursorNS();
    }
}
#endif

void refreshCursorAppearance() {
    auto cursor = static_cast<SimplePlayer*>(OverlayManager::get()->getChildByIDRecursive("cursor-icon"_spr));
    if (!cursor) return;

    auto gm = GameManager::get();
    cursor->updatePlayerFrame(gm->getPlayerDart(), IconType::Wave);
    cursor->setColor(gm->colorForIdx(gm->getPlayerColor()));
    cursor->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
    if (gm->getPlayerGlow()) {
        cursor->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
    } else {
        cursor->disableGlowOutline();
    }
    cursor->setScale(Mod::get()->getSettingValue<int>("cursor-size") / 100.f);
}

class $modify(CCEGLView) {
    static void onModify(auto& self) {
        if (!self.setHookPriorityPre("cocos2d::CCEGLView::swapBuffers", Priority::Late)) {
            log::warn("Could Not Set swapBuffers Hook Priority");
        }
    }

    void swapBuffers() {
        if (g_drawCursor) {
            auto overlay = OverlayManager::get();
            for (auto node : {
                overlay->getChildByID("cursor-trail"_spr),
                overlay->getChildByID("cursor"_spr)
            }) {
                if (!node) continue;
                node->setVisible(true);
                node->visit();
                node->setVisible(false);
            }
        }
        CCEGLView::swapBuffers();
    }
#ifdef GEODE_IS_WINDOWS
    void showCursor(bool state) {
        CCEGLView::showCursor(state && Mod::get()->getSettingValue<bool>("show-cursor"));
    }

    void toggleLockCursor(bool lock) {
        CCEGLView::toggleLockCursor(lock);
        if (!Mod::get()->getSettingValue<bool>("show-cursor")) this->showCursor(false);
    }
#endif
};

class $modify(GJGarageLayer) {
    void onSelect(CCObject* sender) {
        GJGarageLayer::onSelect(sender);
        refreshCursorAppearance();
        refreshTrail();
    }
};

class $modify(CharacterColorPage) {
    void onPlayerColor(CCObject* sender) {
        CharacterColorPage::onPlayerColor(sender);
        refreshCursorAppearance();
    }

    void toggleGlow(CCObject* sender) {
        CharacterColorPage::toggleGlow(sender);
        refreshCursorAppearance();
    }
};
void refreshTrail() {
    auto overlay = OverlayManager::get();
    auto existing = overlay->getChildByID("cursor-trail"_spr);
    if (existing) {
        existing->removeFromParent();
    }
    if (!Mod::get()->getSettingValue<bool>("enable-trail")) return;

    auto gm = GameManager::get();
    auto style = Mod::get()->getSettingValue<std::string>("trail-style");
    int streak = style == "Equipped"
        ? std::max(gm->getPlayerStreak(), 1)
        : std::stoi(style);
    auto file = fmt::format("streak_{:02}_001.png", streak);

    auto texture = CCTextureCache::get()->addImage(file.c_str(), true);
    if (!texture) {
        log::warn("Could Not Load Trail Texture: {}", file);
        return;
    }

    auto color = Mod::get()->getSettingValue<ccColor3B>("trail-color");
    
    auto trail = CCMotionStreak::create(
        0.3f, 2.0f,
        static_cast<float>(Mod::get()->getSettingValue<double>("trail-width")),
        color, texture
    );
    if (!trail) {
        log::warn("Could Not Create The Cursor Trail");
        return;
    }

    if (streak == 6) trail->enableRepeatMode(0.1f);
    trail->setBlendFunc({GL_SRC_ALPHA, GL_ONE});
    trail->setID("cursor-trail"_spr);
    trail->setZOrder(10066);
    trail->setVisible(false);
    overlay->addChild(trail);
}

void createCursorNodes() {
    auto overlay = OverlayManager::get();

    auto existingCursor = overlay->getChildByID("cursor"_spr);
    if (existingCursor) existingCursor->removeFromParent();

    auto existingTrail = overlay->getChildByID("cursor-trail"_spr);
    if (existingTrail) existingTrail->removeFromParent();

    auto cursorIcon = SimplePlayer::create(0);
    if (!cursorIcon || !cursorIcon->m_outlineSprite) {
        log::warn("Could Not Create The Cursor Image");
        return;
    }
    cursorIcon->setID("cursor-icon"_spr);

    auto cursor = CCNode::create();
    if (!cursor) return;
    cursor->addChild(cursorIcon);
    cursor->setContentSize(cursorIcon->m_outlineSprite->getScaledContentSize());
    cursorIcon->setPosition(cursor->getContentSize() / 2);
    cursor->setAnchorPoint({0.77f, 0.5f});
    cursor->setRotation(240.f);
    cursor->setID("cursor"_spr);
    cursor->setZOrder(10067);
    cursor->setVisible(false);
    overlay->addChild(cursor);

    refreshCursorAppearance();
    refreshTrail();
}

class BasicScheduler : public CCObject {
    int m_hideCounter = 0;
public:
    void update(float dt) {
        auto cursor = static_cast<CCNode*>(OverlayManager::get()->getChildByID("cursor"_spr));
        auto trail = static_cast<CCMotionStreak*>(OverlayManager::get()->getChildByID("cursor-trail"_spr));
        if (!cursor) {
            g_drawCursor = false;
            return;
        }

        auto pl = PlayLayer::get();
        bool showCursor = (pl == nullptr) || pl->m_isPaused || pl->m_hasCompletedLevel;

        cursor->setPosition(geode::cocos::getMousePos());
        g_drawCursor = showCursor;

        if (trail) {
            auto icon = static_cast<SimplePlayer*>(OverlayManager::get()->getChildByIDRecursive("cursor-icon"_spr));
            if (icon) trail->setPosition(cursor->convertToWorldSpace(icon->getPosition()));
            if (!showCursor) trail->reset();
        }

#ifdef GEODE_IS_MACOS
        m_hideCounter++;
        if (m_hideCounter >= 300) {
            m_hideCounter = 0;
            platformShowCursorNS();
            if (!Mod::get()->getSettingValue<bool>("show-cursor")) {
                platformHideCursorNS();
            }
        }
    #endif
    }
};

$execute {
    createCursorNodes();

#ifdef GEODE_IS_MACOS
    if (!Mod::get()->getSettingValue<bool>("show-cursor")) {
        platformHideCursorNS();
    }
#endif
#ifdef GEODE_IS_WINDOWS
    if (!Mod::get()->getSettingValue<bool>("show-cursor")) {
        CCEGLView::get()->showCursor(false);
    }
#endif

    Loader::get()->queueInMainThread([] {
        CCScheduler::get()->scheduleUpdateForTarget(new BasicScheduler(), 2000, false);
    });

    listenForSettingChanges<int>("cursor-size", [](int) {
        refreshCursorAppearance();
    });
    listenForSettingChanges<bool>("enable-trail", [](bool) {
        refreshTrail();
    });

    listenForSettingChanges<double>("trail-width", [](double) {
        refreshTrail();
    });
    listenForSettingChanges<std::string>("trail-style", [](std::string) {
        refreshTrail();
    });
    listenForSettingChanges<ccColor3B>("trail-color", [](ccColor3B) {
        refreshTrail();
    });

    listenForSettingChanges<bool>("show-cursor", [](bool value) {
#ifdef GEODE_IS_MACOS
        if (value) {
            platformShowCursorNS();
        } else {
            platformHideCursorNS();
        }
#elif defined(GEODE_IS_WINDOWS)
        CCEGLView::get()->showCursor(value);
#endif
    });
}

$on_game(Loaded) {
    refreshCursorAppearance();
}

$on_game(TexturesLoaded) {
    refreshCursorAppearance();
    refreshTrail();
}
