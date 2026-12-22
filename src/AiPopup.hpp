#pragma once
#include "AiClient.hpp"
#include "core.hpp"

#include <Geode/binding/EditorUI.hpp>
#include <Geode/ui/Popup.hpp>
#include <Geode/ui/TextArea.hpp>
#include <Geode/ui/TextInput.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>
#include <string>
#include <vector>

// Snapshot of the editor taken when the popup opens (main thread only).
struct EditorContext {
    std::string levelName;
    std::string songInfo;
    std::string boundsInfo;
    std::string selectionInfo;   // summary lines + native save-string sample
    int totalObjects = 0;
    int selectionCount = 0;
    int songID = 0;
    int audioTrack = 0;
    std::string songIDs;
    float defaultStartX = 450.f;
};

EditorContext collectEditorContext(EditorUI* ui);

// Material Design 3 popup: prompt field, mode tabs (Layout/Decor/Music/
// Triggers/Ideas), BPM/length/start controls, status area and
// Generate / Auto (offline) / Apply actions.
class AiPopup : public geode::Popup {
public:
    static AiPopup* create(EditorContext context);

protected:
    bool init(EditorContext context);
    void onClose(cocos2d::CCObject* sender) override;

private:
    struct Pill {
        cocos2d::extension::CCScale9Sprite* bg = nullptr;
        cocos2d::CCLabelBMFont* label = nullptr;
        CCMenuItemSpriteExtra* btn = nullptr;
    };

    static constexpr float W = 540.f;
    static constexpr float H = 360.f;

    EditorContext m_ctx;
    ai_editor::AiMode m_mode = ai_editor::AiMode::Layout;
    int m_difficulty = 1;
    bool m_snap = true;
    bool m_webSearch = false;
    bool m_allowFallback = true;
    int m_maxObjects = 500;

    bool m_busy = false;
    bool m_triedFallback = false;
    float m_elapsed = 0.f;
    std::string m_currentModel;
    ai_editor::AiRequestData m_req;
    std::vector<ai_editor::AiObject> m_pending;

    geode::async::TaskHolder<geode::utils::web::WebResponse> m_http;

    geode::TextInput* m_prompt = nullptr;
    geode::TextInput* m_startXInput = nullptr;
    geode::TextInput* m_bpmInput = nullptr;
    geode::TextInput* m_durInput = nullptr;
    geode::SimpleTextArea* m_status = nullptr;
    cocos2d::CCLabelBMFont* m_difficultyLabel = nullptr;
    cocos2d::CCLabelBMFont* m_snapLabel = nullptr;
    cocos2d::CCLabelBMFont* m_webLabel = nullptr;

    std::vector<Pill> m_tabs;
    Pill m_genPill;
    Pill m_autoPill;
    Pill m_applyPill;

    // actions
    void onTab(cocos2d::CCObject* sender);
    void onCycleDifficulty(cocos2d::CCObject* sender);
    void onToggleSnap(cocos2d::CCObject* sender);
    void onToggleWeb(cocos2d::CCObject* sender);
    void onGenerate(cocos2d::CCObject* sender);
    void onAuto(cocos2d::CCObject* sender);
    void onApply(cocos2d::CCObject* sender);
    void onCloseClick(cocos2d::CCObject* sender);
    void onTick(float dt);

    // network flow
    void sendRequest(std::string const& model);
    void onHttpResponse(geode::utils::web::WebResponse res);
    void handleAiFailure(std::string const& error);

    // ui refresh
    void setStatus(std::string const& text, bool error);
    void setBusyUi(bool busy);
    void refreshTabs();
    void refreshChips();
    void refreshApply();

    ai_editor::AiRequestData buildRequestFromUi(std::string const& prompt);
    void readNumericInputs(float& startX, float& bpm, float& duration);
};
