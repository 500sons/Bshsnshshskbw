#include "AiPopup.hpp"

#include "Secret.hpp"
#include "core.hpp"

#include <Geode/binding/GameObject.hpp>
#include <Geode/binding/LevelEditorLayer.hpp>
#include <Geode/binding/UndoObject.hpp>
#include <Geode/ui/Notification.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <random>
#include <sstream>

using namespace geode::prelude;
using namespace ai_editor;

namespace {

// ---- Material Design 3 (dark) palette -------------------------------------
ccColor3B rgb(int r, int g, int b) {
    return {
        static_cast<GLubyte>(r),
        static_cast<GLubyte>(g),
        static_cast<GLubyte>(b)};
}
ccColor4B rgba(int r, int g, int b, int a = 255) {
    return {
        static_cast<GLubyte>(r),
        static_cast<GLubyte>(g),
        static_cast<GLubyte>(b),
        static_cast<GLubyte>(a)};
}

ccColor3B const kSurface = rgb(17, 18, 22);            // window background
ccColor3B const kSurfaceContainer = rgb(32, 34, 40);   // cards / fields
ccColor3B const kSurfaceHigh = rgb(44, 48, 56);        // raised elements
ccColor3B const kPrimary = rgb(168, 199, 250);         // filled buttons
ccColor3B const kOnPrimary = rgb(10, 48, 95);
ccColor3B const kPrimaryContainer = rgb(0, 74, 119);   // selected chips/tabs
ccColor3B const kOnPrimaryContainer = rgb(214, 227, 253);
ccColor3B const kOnSurface = rgb(226, 232, 240);
ccColor3B const kOnVariant = rgb(178, 184, 196);
ccColor3B const kOutline = rgb(120, 125, 135);
ccColor3B const kError = rgb(242, 184, 181);

// Rounded rectangle built at 2x and scaled down (crisp corners), with an
// optional outline copy behind it. Material cards use a 16-28px radius look;
// square02b at half scale gives that soft M3 corner.
CCScale9Sprite* roundedRect(float w, float h, ccColor3B fill, ccColor3B border, bool drawBorder = true) {
    auto spr = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
    spr->setContentSize({w * 2, h * 2});
    spr->setScale(.5f);
    spr->setColor(fill);
    if (drawBorder) {
        auto b = CCScale9Sprite::create("square02b_001.png", {0, 0, 80, 80});
        b->setContentSize({w * 2 + 5.f, h * 2 + 5.f});
        b->setPosition({w, h});
        b->setColor(border);
        spr->addChild(b, -1);
    }
    return spr;
}

CCLabelBMFont* makeLabel(std::string const& text, char const* font, float netScale, ccColor3B color) {
    auto lbl = CCLabelBMFont::create(text.c_str(), font);
    lbl->setScale(netScale);
    lbl->setColor(color);
    return lbl;
}

// A Material pill button (full rounding, filled/tonal container look).
struct PillParts {
    CCScale9Sprite* bg = nullptr;
    CCLabelBMFont* label = nullptr;
    CCMenuItemSpriteExtra* btn = nullptr;
};

PillParts makePill(
    CCMenu* menu, float x, float y, float w, float h,
    std::string const& text, float labelScale,
    CCObject* target, SEL_MenuHandler sel,
    ccColor3B fill, ccColor3B border, ccColor3B textColor
) {
    PillParts p;
    p.bg = roundedRect(w, h, fill, border);
    p.label = makeLabel(text, "bigFont.fnt", labelScale * 2.f, textColor);
    p.label->setPosition({w, h}); // 2x space inside the scaled bg
    p.bg->addChild(p.label);
    p.btn = CCMenuItemSpriteExtra::create(p.bg, target, sel);
    p.btn->m_scaleMultiplier = 1.06f;
    p.btn->setPosition({x, y});
    menu->addChild(p.btn);
    return p;
}

std::string modePlaceholder(AiMode mode) {
    switch (mode) {
        case AiMode::Layout:
            return "Опиши лейаут: кубы, двойные шипы, корабль в конце...";
        case AiMode::Decor:
            return "Опиши декор: тёмный неон, цепи и свечение вокруг структуры...";
        case AiMode::Music:
            return "Название песни или стиль. BPM и длину укажи в полях ниже...";
        case AiMode::Triggers:
            return "Опиши эффекты: пульс в такт, смена цвета, плавный подъём...";
        case AiMode::Ideas:
            return "Спроси совет: что добавить, как украсить, как синкануть...";
    }
    return "Опиши, что построить...";
}

std::string modeHint(AiMode mode) {
    switch (mode) {
        case AiMode::Layout:
            return "Layout: AI построит проходимый кусок уровня от Start X. Потом нажми Apply.";
        case AiMode::Decor:
            return "Decor: выдели структуру в редакторе, опиши стиль - AI украсит её без шипов и триггеров.";
        case AiMode::Music:
            return "Music: впиши BPM и длину песни - препятствия встанут точно на биты. Песня уже стоит в настройках уровня.";
        case AiMode::Triggers:
            return "Triggers: цветные пульсы, перекраски и движения над структурой. Цели - группы объектов.";
        case AiMode::Ideas:
            return "Ideas: AI ничего не ставит, а даёт советы текстом по твоему уровню и выделению.";
    }
    return "";
}

float snap30v(float v) { return std::round(v / 30.f) * 30.f; }

} // namespace

// ---- Editor context ---------------------------------------------------------

EditorContext collectEditorContext(EditorUI* ui) {
    EditorContext ctx;
    auto editor = LevelEditorLayer::get();
    if (!editor && ui) editor = ui->m_editorLayer;
    if (!editor) {
        ctx.songInfo = "unknown";
        return ctx;
    }

    if (auto level = editor->m_level) {
        ctx.levelName = level->m_levelName;
        ctx.songID = level->m_songID;
        ctx.audioTrack = level->m_audioTrack;
        ctx.songIDs = level->m_songIDs;
    }

    if (!ctx.songIDs.empty()) {
        ctx.songInfo = "songs " + ctx.songIDs;
    } else if (ctx.songID != 0) {
        ctx.songInfo = "Newgrounds/custom song #" + std::to_string(ctx.songID);
    } else if (ctx.audioTrack != 0) {
        ctx.songInfo = "official track #" + std::to_string(ctx.audioTrack);
    } else {
        ctx.songInfo = "no song set in level settings (write the song name and BPM in the prompt)";
    }

    // Whole-level bounds (one cheap pass; placement never iterates again).
    float minX = INFINITY, minY = INFINITY, maxX = -INFINITY, maxY = -INFINITY;
    int count = 0;
    if (auto arr = editor->m_objects) {
        unsigned total = arr->count();
        ctx.totalObjects = static_cast<int>(total);
        for (unsigned i = 0; i < total; i++) {
            auto obj = static_cast<GameObject*>(arr->objectAtIndex(i));
            if (!obj) continue;
            auto p = obj->getPosition();
            minX = std::min(minX, p.x); maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y); maxY = std::max(maxY, p.y);
            count++;
        }
    }
    bool hasBounds = count > 0 && std::isfinite(minX);
    if (hasBounds) {
        ctx.boundsInfo = std::to_string(count) + " objects, x " +
            fmtNum(minX) + ".." + fmtNum(maxX) + ", y " +
            fmtNum(minY) + ".." + fmtNum(maxY);
    }

    // Selection summary + a small native save-string sample for style/IDs.
    float selMinX = INFINITY;
    if (ui) {
        if (auto sel = ui->getSelectedObjects()) {
            std::ostringstream ss;
            unsigned total = sel->count();
            ctx.selectionCount = static_cast<int>(total);
            unsigned shown = std::min(total, 40u);
            for (unsigned i = 0; i < shown; i++) {
                auto obj = static_cast<GameObject*>(sel->objectAtIndex(i));
                if (!obj) continue;
                auto p = obj->getPosition();
                selMinX = std::min(selMinX, p.x);
                ss << "id=" << obj->m_objectID << " @" << fmtNum(p.x) << "," << fmtNum(p.y)
                   << " r=" << fmtNum(obj->getRotation())
                   << " s=" << fmtNum(obj->m_scaleX) << "x" << fmtNum(obj->m_scaleY) << "\n";
            }
            if (total > shown) ss << "... and " << (total - shown) << " more\n";
            // Native strings (real GD format) for the first few objects:
            // the AI can legitimately reuse these IDs and properties.
            unsigned samples = std::min(total, 8u);
            if (samples > 0) ss << "Native sample (id,x,y,...):\n";
            for (unsigned i = 0; i < samples; i++) {
                auto obj = static_cast<GameObject*>(sel->objectAtIndex(i));
                if (!obj) continue;
                ss << truncateUtf8(obj->getSaveString(editor), 180) << "\n";
            }
            ctx.selectionInfo = trimCopy(ss.str());
        }
    }

    if (ctx.selectionCount > 0 && std::isfinite(selMinX)) {
        ctx.defaultStartX = std::max(315.f, snap30v(selMinX));
    } else if (hasBounds) {
        ctx.defaultStartX = std::max(450.f, snap30v(maxX + 360.f));
    } else {
        ctx.defaultStartX = 450.f;
    }
    return ctx;
}

// ---- Popup lifecycle --------------------------------------------------------

AiPopup* AiPopup::create(EditorContext context) {
    auto ret = new AiPopup();
    if (ret->init(std::move(context))) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool AiPopup::init(EditorContext context) {
    if (!Popup::init(W, H)) return false;
    m_ctx = std::move(context);

    // Hide GD's default popup chrome; the whole window is custom M3.
    if (m_bgSprite) m_bgSprite->setVisible(false);
    if (m_closeBtn) m_closeBtn->setVisible(false);

    auto mod = Mod::get();
    m_maxObjects = std::max(10, mod->getSettingValue<int>("max-objects"));
    m_snap = mod->getSettingValue<bool>("snap-default");
    m_webSearch = mod->getSettingValue<bool>("music-search-default");
    m_allowFallback = mod->getSettingValue<bool>("fallback-model");
    m_difficulty = std::max(0, std::min(4, mod->getSavedValue<int>("difficulty", 1)));

    // Window surface.
    auto window = roundedRect(W, H, kSurface, kPrimaryContainer);
    window->setPosition({W / 2, H / 2});
    m_mainLayer->addChild(window, -10);

    // Header: AI chip + title + level subtitle.
    auto chipBg = roundedRect(56, 24, kPrimary, kPrimary);
    chipBg->setPosition({24 + 28, H - 26});
    m_mainLayer->addChild(chipBg, 1);
    auto chipLbl = makeLabel("AI", "bigFont.fnt", .55f * 2.f, kOnPrimary);
    chipLbl->setPosition({56, 24});
    chipBg->addChild(chipLbl);

    auto title = makeLabel("AI Editor", "bigFont.fnt", .62f, kOnSurface);
    title->setAnchorPoint({0.f, .5f});
    title->setPosition({92, H - 26});
    m_mainLayer->addChild(title, 1);

    std::string sub = m_ctx.levelName.empty() ? "Untitled level" : truncateUtf8(m_ctx.levelName, 44);
    sub += "  |  " + std::to_string(m_ctx.totalObjects) + " obj";
    if (m_ctx.selectionCount > 0) {
        sub += "  |  selected: " + std::to_string(m_ctx.selectionCount);
    }
    sub += "  |  song: " + truncateUtf8(m_ctx.songInfo, 38);
    auto subtitle = makeLabel(sub, "chatFont.fnt", .36f, kOnVariant);
    subtitle->setAnchorPoint({0.f, .5f});
    subtitle->setPosition({92, H - 48});
    m_mainLayer->addChild(subtitle, 1);

    auto menu = CCMenu::create();
    menu->setPosition({0, 0});
    m_mainLayer->addChild(menu, 5);

    // Close (X) pill.
    {
        auto p = makePill(menu, W - 39, H - 26, 30, 30, "X", .5f,
            this, menu_selector(AiPopup::onCloseClick),
            kSurfaceHigh, kOutline, kOnSurface);
        (void)p;
    }

    // Mode tabs (segmented buttons).
    {
        float tabW[5] = {92, 86, 86, 104, 86};
        float total = 0;
        for (float w : tabW) total += w;
        total += 6.f * 4;
        float x = (W - total) / 2;
        float y = H - 82;
        auto segBg = roundedRect(total + 10, 40, kSurfaceContainer, kOutline);
        segBg->setPosition({W / 2, y});
        m_mainLayer->addChild(segBg, 0);
        for (int i = 0; i < 5; i++) {
            auto mode = static_cast<AiMode>(i);
            auto p = makePill(menu, x + tabW[i] / 2, y, tabW[i], 32,
                modeTabLabel(mode), .45f,
                this, menu_selector(AiPopup::onTab),
                kSurfaceContainer, kOutline, kOnVariant);
            p.btn->setTag(i);
            m_tabs.push_back(Pill{p.bg, p.label, p.btn});
            x += tabW[i] + 6.f;
        }
    }

    // Prompt (multiline outlined field).
    {
        float fw = W - 48;
        float fh = 60;
        float cx = W / 2;
        float cy = 250;
        auto bg = roundedRect(fw, fh, kSurfaceContainer, kOutline);
        bg->setPosition({cx, cy});
        m_mainLayer->addChild(bg, 1);
        m_prompt = geode::TextInput::createMultiline(
            {fw - 18, fh - 12}, modePlaceholder(m_mode), "chatFont.fnt");
        m_prompt->hideBG();
        m_prompt->setCommonFilter(geode::CommonFilter::Text);
        m_prompt->setMaxCharCount(800);
        m_prompt->setFontScale(.55f);
        m_prompt->setPlaceholderScale(.55f);
        m_prompt->setTextColor(rgba(226, 232, 240));
        m_prompt->setPlaceholderColor(rgba(150, 155, 165));
        m_prompt->setAlignment(geode::Label::Alignment::Left);
        m_prompt->setString(mod->getSavedValue<std::string>("last-prompt", ""));
        m_prompt->setPosition({cx, cy});
        m_mainLayer->addChild(m_prompt, 2);
    }

    // Numeric inputs: Start X / BPM / Length.
    auto makeSmallField = [&](float cx, float w, std::string const& label,
                              std::string const& value, TextInput** out) {
        auto lab = makeLabel(label, "chatFont.fnt", .34f, kOnVariant);
        lab->setAnchorPoint({.5f, .5f});
        lab->setPosition({cx, 205});
        m_mainLayer->addChild(lab, 1);
        auto bg = roundedRect(w, 30, kSurfaceContainer, kOutline);
        bg->setPosition({cx, 184});
        m_mainLayer->addChild(bg, 1);
        auto ti = geode::TextInput::create({w - 14, 24}, "", "bigFont.fnt");
        ti->hideBG();
        ti->setCommonFilter(geode::CommonFilter::Uint);
        ti->setMaxCharCount(7);
        ti->setFontScale(.55f);
        ti->setString(value);
        ti->setTextColor(rgba(226, 232, 240));
        ti->setPosition({cx, 184});
        m_mainLayer->addChild(ti, 2);
        *out = ti;
    };
    makeSmallField(24 + 78, 156, "START X", fmtNum(m_ctx.defaultStartX), &m_startXInput);
    makeSmallField(24 + 156 + 12 + 52, 104, "BPM",
        std::to_string(std::max(40, mod->getSettingValue<int>("default-bpm"))), &m_bpmInput);
    makeSmallField(24 + 156 + 12 + 104 + 12 + 78, 156, "LENGTH, SEC",
        std::to_string(std::max(5, mod->getSettingValue<int>("default-duration"))), &m_durInput);

    // Chips row: difficulty cycle / snap toggle / online-music toggle.
    {
        float y = 152;
        auto diff = makePill(menu, 24 + 85, y, 170, 30, "Difficulty", .42f,
            this, menu_selector(AiPopup::onCycleDifficulty),
            kSurfaceHigh, kOutline, kOnSurface);
        m_difficultyLabel = diff.label;
        auto snap = makePill(menu, 24 + 170 + 12 + 58, y, 116, 30, "Snap: ON", .42f,
            this, menu_selector(AiPopup::onToggleSnap),
            kSurfaceHigh, kOutline, kOnSurface);
        m_snapLabel = snap.label;
        auto web = makePill(menu, 24 + 170 + 12 + 116 + 12 + 86, y, 172, 30, "Online music: OFF", .4f,
            this, menu_selector(AiPopup::onToggleWeb),
            kSurfaceHigh, kOutline, kOnSurface);
        m_webLabel = web.label;
    }

    // Status text.
    m_status = geode::SimpleTextArea::create(modeHint(m_mode), "chatFont.fnt", .4f, W - 48);
    m_status->setMaxLines(3);
    m_status->setColor(kOnVariant);
    m_status->setAnchorPoint({0.f, 1.f});
    m_status->setPosition({24, 132});
    m_mainLayer->addChild(m_status, 1);

    // Bottom actions: Generate (filled) / Auto offline (tonal) / Apply.
    {
        float y = 32;
        auto gen = makePill(menu, 24 + 88, y, 176, 38, "Generate", .48f,
            this, menu_selector(AiPopup::onGenerate),
            kPrimary, kPrimary, kOnPrimary);
        m_genPill = Pill{gen.bg, gen.label, gen.btn};
        auto aut = makePill(menu, 24 + 176 + 12 + 75, y, 150, 38, "Auto (offline)", .42f,
            this, menu_selector(AiPopup::onAuto),
            kSurfaceHigh, kOutline, kOnSurface);
        m_autoPill = Pill{aut.bg, aut.label, aut.btn};
        auto app = makePill(menu, 24 + 176 + 12 + 150 + 12 + 62, y, 124, 38, "Apply", .48f,
            this, menu_selector(AiPopup::onApply),
            kSurfaceHigh, kOutline, kOnVariant);
        m_applyPill = Pill{app.bg, app.label, app.btn};
    }

    refreshTabs();
    refreshChips();
    refreshApply();
    this->schedule(schedule_selector(AiPopup::onTick), .5f);
    return true;
}

void AiPopup::onClose(CCObject* sender) {
    if (m_busy) {
        setStatus("AI ещё работает. Нажми Cancel, чтобы остановить запрос.", true);
        return;
    }
    Popup::onClose(sender);
}

void AiPopup::onCloseClick(CCObject* sender) {
    this->onClose(sender);
}

// ---- small callbacks --------------------------------------------------------

void AiPopup::onTab(CCObject* sender) {
    if (m_busy) return;
    int idx = static_cast<CCNode*>(sender)->getTag();
    if (idx < 0 || idx > 4) return;
    m_mode = static_cast<AiMode>(idx);
    refreshTabs();
    if (m_prompt) m_prompt->setPlaceholder(modePlaceholder(m_mode));
    if (m_pending.empty()) setStatus(modeHint(m_mode), false);
}

void AiPopup::onCycleDifficulty(CCObject* sender) {
    if (m_busy) return;
    (void)sender;
    m_difficulty = (m_difficulty + 1) % 5;
    refreshChips();
}

void AiPopup::onToggleSnap(CCObject* sender) {
    if (m_busy) return;
    (void)sender;
    m_snap = !m_snap;
    refreshChips();
}

void AiPopup::onToggleWeb(CCObject* sender) {
    if (m_busy) return;
    (void)sender;
    m_webSearch = !m_webSearch;
    refreshChips();
}

void AiPopup::onTick(float dt) {
    if (!m_busy) return;
    m_elapsed += dt;
    int dots = static_cast<int>(m_elapsed * 2.f) % 4;
    std::string model = m_currentModel == ai_editor_secret::kFallbackModel
        ? "fallback model" : "primary model";
    setStatus("AI thinks" + std::string(dots, '.') + "  " +
        std::to_string(static_cast<int>(m_elapsed)) + "s (" + model + ")", false);
}

// ---- generation flow --------------------------------------------------------

AiRequestData AiPopup::buildRequestFromUi(std::string const& prompt) {
    float startX, bpm, duration;
    readNumericInputs(startX, bpm, duration);
    AiRequestData req;
    req.mode = m_mode;
    req.prompt = prompt;
    req.difficulty = m_difficulty;
    req.bpm = bpm;
    req.durationSec = duration;
    req.startX = startX;
    req.webSearch = m_webSearch && (m_mode == AiMode::Music || m_mode == AiMode::Ideas);
    req.maxObjects = m_maxObjects;
    req.levelName = m_ctx.levelName;
    req.songInfo = m_ctx.songInfo;
    req.boundsInfo = m_ctx.boundsInfo;
    req.selectionInfo = m_ctx.selectionInfo;
    return req;
}

void AiPopup::readNumericInputs(float& startX, float& bpm, float& duration) {
    auto mod = Mod::get();
    int sx = m_startXInput ? parseIntOr(m_startXInput->getString(), static_cast<int>(m_ctx.defaultStartX)) : 450;
    int bp = m_bpmInput ? parseIntOr(m_bpmInput->getString(), mod->getSettingValue<int>("default-bpm")) : 140;
    int du = m_durInput ? parseIntOr(m_durInput->getString(), mod->getSettingValue<int>("default-duration")) : 60;
    startX = clampFloat(static_cast<float>(sx), 0.f, 390000.f);
    bpm = clampFloat(static_cast<float>(bp), 40.f, 300.f);
    duration = clampFloat(static_cast<float>(du), 5.f, 600.f);
}

void AiPopup::onGenerate(CCObject* sender) {
    (void)sender;
    if (m_busy) {
        m_http.cancel();
        m_busy = false;
        setBusyUi(false);
        setStatus("Запрос отменён.", false);
        return;
    }
    std::string prompt = m_prompt ? trimCopy(m_prompt->getString()) : "";
    if (prompt.empty() && m_mode != AiMode::Music) {
        setStatus("Сначала напиши prompt в поле выше.", true);
        return;
    }
    m_req = buildRequestFromUi(prompt);
    m_pending.clear();
    refreshApply();
    m_triedFallback = false;
    m_busy = true;
    m_elapsed = 0.f;
    setBusyUi(true);
    setStatus("Отправляю запрос в xKiro...", false);
    auto mod = Mod::get();
    mod->setSavedValue<std::string>("last-prompt", prompt);
    mod->setSavedValue<int>("difficulty", m_difficulty);
    sendRequest(ai_editor_secret::kPrimaryModel);
}

void AiPopup::sendRequest(std::string const& model) {
    m_currentModel = model;
    auto body = buildRequestBody(model, m_req);
    auto req = geode::utils::web::WebRequest();
    req.header("Authorization", std::string("Bearer ") + ai_editor_secret::kApiKey);
    req.header("Content-Type", "application/json");
    req.bodyJSON(body);
    req.timeout(asp::Duration::fromSecs(300));
    m_http.spawn(req.post(ai_editor_secret::kApiUrl),
        [this](geode::utils::web::WebResponse res) { this->onHttpResponse(std::move(res)); });
}

void AiPopup::handleAiFailure(std::string const& error) {
    // One automatic retry with the fallback model, exactly like Danik asked.
    if (!m_triedFallback && m_allowFallback &&
        m_currentModel == ai_editor_secret::kPrimaryModel) {
        m_triedFallback = true;
        m_elapsed = 0.f;
        m_busy = true;
        setBusyUi(true);
        setStatus("Primary model error: " + truncateUtf8(error, 140) +
            "\nTrying fallback model...", true);
        sendRequest(ai_editor_secret::kFallbackModel);
        return;
    }

    m_busy = false;
    setBusyUi(false);

    // Last resort for gameplay modes: an offline beat-synced layout is
    // better than nothing, and it works with a dead key / no internet.
    if (m_req.mode == AiMode::Layout || m_req.mode == AiMode::Music) {
        onAuto(nullptr);
        setStatus("AI недоступен (" + truncateUtf8(error, 110) +
            "). Сделал офлайн-лейаут вместо него - жми Apply. (" +
            std::string(m_pending.size() ? std::to_string(m_pending.size()) : "0") + " объектов)", true);
        return;
    }
    setStatus("Ошибка AI: " + error +
        "\nПопробуй другой prompt или вкладку Layout/Music (там есть Auto).", true);
}

void AiPopup::onHttpResponse(geode::utils::web::WebResponse res) {
    if (!res.ok()) {
        int code = res.code();
        std::string raw = res.string().unwrapOr("");
        matjson::Value errJson;
        if (auto parsed = matjson::parse(raw)) errJson = parsed.unwrap();
        std::string err = extractApiError(errJson, raw, code);
        if (err.empty()) {
            err = "HTTP " + std::to_string(code) +
                " (check internet, key in Secret.hpp, and model names)";
        }
        handleAiFailure(err);
        return;
    }

    auto json = res.json();
    if (!json) {
        handleAiFailure("Bad JSON in API response.");
        return;
    }
    auto parsed = parseChatResponse(json.unwrap(), m_req.mode);
    if (!parsed.ok) {
        handleAiFailure(parsed.error.empty() ? "AI parse error." : parsed.error);
        return;
    }

    m_busy = false;
    setBusyUi(false);

    if (m_req.mode == AiMode::Ideas) {
        m_pending.clear();
        refreshApply();
        setStatus(parsed.reply.empty() ? "AI ничего не ответил." : parsed.reply, false);
        return;
    }

    ValidateOptions vo;
    vo.mode = m_req.mode;
    vo.snapToGrid = m_snap && m_req.mode != AiMode::Music;
    vo.maxObjects = m_maxObjects;
    ValidateStats stats;
    auto valid = validateObjects(parsed.objects, vo, &stats);
    if (valid.empty()) {
        std::string why = "AI вернул 0 usable объектов (сырых: " +
            std::to_string(parsed.objects.size()) + ", отброшено: " +
            std::to_string(stats.droppedInvalid + stats.droppedByMode) + ").";
        handleAiFailure(why);
        return;
    }

    m_pending = valid;
    auto mod = Mod::get();
    mod->setSavedValue<int>("difficulty", m_difficulty);
    std::string text = parsed.reply.empty()
        ? "Готово."
        : parsed.reply;
    text += "\nReady: " + std::to_string(valid.size()) + " объектов. Жми Apply.";
    if (stats.droppedInvalid + stats.droppedByMode > 0) {
        text += " (отброшено модом: " +
            std::to_string(stats.droppedInvalid + stats.droppedByMode) + ")";
    }
    setStatus(text, false);
    refreshApply();
    Notification::create(
        "AI Editor: ready " + std::to_string(valid.size()) + " objects",
        geode::NotificationIcon::Success)->show();
}

void AiPopup::onAuto(CCObject* sender) {
    (void)sender;
    if (m_busy) return;
    if (m_mode != AiMode::Layout && m_mode != AiMode::Music) {
        setStatus("Auto (offline) строит Layout/Music. Переключи вкладку выше.", true);
        return;
    }
    float startX, bpm, duration;
    readNumericInputs(startX, bpm, duration);
    GenParams gp;
    gp.mode = m_mode;
    gp.startX = startX;
    gp.durationSec = duration;
    gp.bpm = bpm;
    gp.difficulty = m_difficulty;
    gp.maxObjects = m_maxObjects;
    // Seed from time + prompt text: same prompt in the same second gives
    // the same layout, everything else varies.
    uint32_t seed = static_cast<uint32_t>(
        std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count());
    if (m_prompt) {
        for (char c : m_prompt->getString()) seed = seed * 131u + static_cast<uint32_t>(c);
    }
    gp.seed = seed;

    auto objs = proceduralGenerate(gp);
    ValidateOptions vo;
    vo.mode = m_mode;
    vo.snapToGrid = false; // generator already places objects correctly
    vo.maxObjects = m_maxObjects;
    m_pending = validateObjects(objs, vo, nullptr);
    refreshApply();
    if (m_pending.empty()) {
        setStatus("Auto: не получилось сгенерировать (проверь Start X и длину).", true);
        return;
    }
    setStatus("Auto (offline): " + std::to_string(m_pending.size()) +
        " объектов. В Music препятствия стоят на битах. Жми Apply.", false);
}

void AiPopup::onApply(CCObject* sender) {
    (void)sender;
    if (m_busy || m_pending.empty()) return;

    auto editor = LevelEditorLayer::get();
    if (!editor || !editor->m_editorUI) {
        setStatus("Редактор не найден. Открой уровень в редакторе ещё раз.", true);
        return;
    }

    // Final safety net: ask the game itself which IDs exist (distinct IDs
    // only, so this stays cheap even for thousands of objects).
    std::map<int, bool> exists;
    std::vector<AiObject> filtered;
    filtered.reserve(m_pending.size());
    int droppedUnknown = 0;
    for (auto const& o : m_pending) {
        auto it = exists.find(o.id);
        if (it == exists.end()) {
            auto test = GameObject::createWithKey(o.id);
            it = exists.emplace(o.id, test != nullptr).first;
        }
        if (it->second) {
            filtered.push_back(o);
        } else {
            droppedUnknown++;
        }
    }
    if (filtered.empty()) {
        setStatus("Все ID отклонила игра. Попробуй другой prompt.", true);
        return;
    }

    std::string data = toObjectString(filtered);
    auto created = editor->createObjectsFromString(data, true, true);
    if (!created || created->count() == 0) {
        setStatus("Игра не смогла поставить объекты. Попробуй ещё раз или уменьши количество.", true);
        return;
    }

    // One undo step for the whole generation, then select the result so it
    // is easy to tweak or delete.
    editor->addToUndoList(UndoObject::createWithArray(created, UndoCommand::Paste), false);
    editor->m_editorUI->deselectAll();
    editor->m_editorUI->selectObjects(created, true);
    editor->m_editorUI->updateButtons();

    auto msg = "AI Editor: placed " + std::to_string(created->count()) + " objects" +
        (droppedUnknown > 0
            ? " (" + std::to_string(droppedUnknown) + " unknown IDs dropped)"
            : "");
    Notification::create(msg, geode::NotificationIcon::Success)->show();
    m_pending.clear();
    refreshApply();
    this->onClose(nullptr);
}

// ---- UI refresh -------------------------------------------------------------

void AiPopup::setStatus(std::string const& text, bool error) {
    if (!m_status) return;
    m_status->setText(text);
    m_status->setColor(error ? kError : kOnVariant);
}

void AiPopup::setBusyUi(bool busy) {
    if (m_genPill.label) m_genPill.label->setString(busy ? "Cancel" : "Generate");
    if (m_genPill.btn) m_genPill.btn->setEnabled(true); // always clickable: it cancels
    if (m_autoPill.btn) m_autoPill.btn->setEnabled(!busy);
    for (auto& tab : m_tabs) {
        if (tab.btn) tab.btn->setEnabled(!busy);
    }
    refreshApply();
}

void AiPopup::refreshTabs() {
    for (size_t i = 0; i < m_tabs.size(); i++) {
        bool selected = static_cast<int>(i) == static_cast<int>(m_mode);
        if (m_tabs[i].bg) {
            m_tabs[i].bg->setColor(selected ? kPrimaryContainer : kSurfaceContainer);
        }
        if (m_tabs[i].label) {
            m_tabs[i].label->setColor(selected ? kOnPrimaryContainer : kOnVariant);
        }
    }
}

void AiPopup::refreshChips() {
    if (m_difficultyLabel) {
        m_difficultyLabel->setString(
            ("Difficulty: " + difficultyNames().at(
                std::max(0, std::min(4, m_difficulty)))).c_str());
    }
    if (m_snapLabel) {
        m_snapLabel->setString(m_snap ? "Snap: ON" : "Snap: OFF");
        m_snapLabel->setColor(m_snap ? kOnPrimaryContainer : kOnVariant);
    }
    if (m_webLabel) {
        m_webLabel->setString(m_webSearch ? "Online music: ON" : "Online music: OFF");
        m_webLabel->setColor(m_webSearch ? kOnPrimaryContainer : kOnVariant);
    }
}

void AiPopup::refreshApply() {
    bool ready = !m_busy && !m_pending.empty();
    if (m_applyPill.bg) {
        m_applyPill.bg->setColor(ready ? kPrimaryContainer : kSurfaceHigh);
    }
    if (m_applyPill.label) {
        m_applyPill.label->setColor(ready ? kOnPrimaryContainer : kOnVariant);
        m_applyPill.label->setString(
            ready ? ("Apply (" + std::to_string(m_pending.size()) + ")").c_str() : "Apply");
    }
    if (m_applyPill.btn) m_applyPill.btn->setEnabled(ready);
}
