#include "AiPopup.hpp"

#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

// AI Editor button in the level editor, sitting right next to the music
// playtest button. Material Design 3 look: a filled rounded-square FAB in
// the primary color with an "AI" label - drawn from primitives so it does
// not depend on any game sprite.
class $modify(AiEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) return false;

        if (!Mod::get()->getSettingValue<bool>("show-button")) {
            return true;
        }

        constexpr float S = 44.f; // button size

        auto bg = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        bg->setContentSize({S * 2, S * 2});
        bg->setScale(.5f);
        bg->setColor({168, 199, 250}); // M3 primary
        // Soft outline copy behind, like a tonal-elevation border.
        auto border = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        border->setContentSize({S * 2 + 5.f, S * 2 + 5.f});
        border->setPosition({S, S});
        border->setColor({214, 227, 253}); // on-primary-container tint rim
        bg->addChild(border, -1);

        auto label = CCLabelBMFont::create("AI", "bigFont.fnt");
        label->setScale(.8f * 2.f); // bg is scaled .5, labels inside are doubled
        label->setPosition({S, S});
        label->setColor({10, 48, 95}); // on-primary
        bg->addChild(label);

        auto btn = CCMenuItemSpriteExtra::create(
            bg, this, menu_selector(AiEditorUI::onAiEditor));
        btn->m_scaleMultiplier = 1.08f;
        btn->setID("ai-editor-button"_spr);

        auto menu = CCMenu::create();
        menu->setID("ai-editor-menu"_spr);
        menu->setContentSize({0, 0});
        menu->addChild(btn);
        this->addChild(menu);

        // Place it just right of the music playtest button when the node
        // IDs are available; otherwise use a sane spot on the left edge.
        auto winSize = CCDirector::get()->getWinSize();
        CCPoint pos = ccp(28.f, winSize.height / 2 + 95.f);
        if (auto playback = this->getChildByID("playback-menu")) {
            if (auto music = playback->getChildByID("music-playback-button")) {
                auto world = playback->convertToWorldSpace(music->getPosition());
                pos = ccp(world.x + music->getScaledContentWidth() / 2 + 30.f, world.y);
            }
        }
        menu->setPosition(pos);
        return true;
    }

    void onAiEditor(CCObject* sender) {
        (void)sender;
        auto context = collectEditorContext(this);
        if (auto popup = AiPopup::create(std::move(context))) {
            popup->show();
        }
    }
};
