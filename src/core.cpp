#include "core.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <random>
#include <set>

namespace ai_editor {

std::string modeName(AiMode mode) {
    switch (mode) {
        case AiMode::Layout: return "LAYOUT";
        case AiMode::Decor: return "DECOR";
        case AiMode::Music: return "MUSIC";
        case AiMode::Triggers: return "TRIGGERS";
        case AiMode::Ideas: return "IDEAS";
    }
    return "LAYOUT";
}

std::string modeTabLabel(AiMode mode) {
    switch (mode) {
        case AiMode::Layout: return "Layout";
        case AiMode::Decor: return "Decor";
        case AiMode::Music: return "Music";
        case AiMode::Triggers: return "Triggers";
        case AiMode::Ideas: return "Ideas";
    }
    return "Layout";
}

std::vector<std::string> const& difficultyNames() {
    static std::vector<std::string> const names = {
        "Easy", "Normal", "Hard", "Insane", "Demon"};
    return names;
}

std::vector<int> const& allowedPropKeys() {
    // 7/8/9 RGB, 10 duration, 11 touch-triggered, 17 blending,
    // 23 target color channel, 28/29 move offset, 35 opacity,
    // 45/46/47 pulse fade-in/hold/fade-out, 51 target group,
    // 52 target group B / pulse group mode, 58/59 lock to player X/Y,
    // 68 rotate degrees, 69 times360, 70 lock object rotation,
    // 71 secondary group, 72/73 follow X/Y mod.
    static std::vector<int> const keys = {
        7, 8, 9, 10, 11, 17, 23, 28, 29, 35, 45, 46, 47, 51, 52,
        58, 59, 68, 69, 70, 71, 72, 73};
    return keys;
}

std::string fmtNum(double v) {
    if (!std::isfinite(v)) return "0";
    double rounded = std::round(v);
    if (std::fabs(v - rounded) < 0.0005 && std::fabs(v) < 1e9) {
        return std::to_string(static_cast<long long>(rounded));
    }
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.3f", v);
    std::string s(buf);
    if (s.find('.') != std::string::npos) {
        while (!s.empty() && s.back() == '0') s.pop_back();
        if (!s.empty() && s.back() == '.') s.pop_back();
    }
    if (s == "-0") s = "0";
    return s;
}

std::string fmtNum(float v) { return fmtNum(static_cast<double>(v)); }

namespace {

bool isTriggerLikeId(int id) {
    // Early 2.0 trigger block + the 2.2 pulse trigger. Used to keep
    // triggers out of pure Decor generations.
    if (id >= 895 && id <= 925) return true;
    if (id == 1006) return true;  // pulse trigger
    if (id == 1148) return true;  // random trigger
    if (id == 1616) return true;  // end trigger
    return false;
}

float snap30(float v) { return std::round(v / 30.f) * 30.f; }

} // namespace

std::string toObjectString(std::vector<AiObject> const& objects) {
    std::string out;
    out.reserve(objects.size() * 24);
    for (auto const& o : objects) {
        out += "1," + std::to_string(o.id);
        out += ",2," + fmtNum(o.x);
        out += ",3," + fmtNum(o.y);
        if (o.flipX) out += ",4,1";
        if (o.flipY) out += ",5,1";
        if (o.rotation != 0.f) out += ",6," + fmtNum(o.rotation);
        if (o.mainColor > 0) out += ",21," + std::to_string(o.mainColor);
        if (o.detailColor > 0) out += ",22," + std::to_string(o.detailColor);
        if (o.zLayer != 0) out += ",24," + std::to_string(o.zLayer);
        if (o.zOrder != 0) out += ",25," + std::to_string(o.zOrder);
        if (o.scale != 1.f) out += ",32," + fmtNum(o.scale);
        if (o.scaleX != 1.f || o.scaleY != 1.f) {
            out += ",128," + fmtNum(o.scale * o.scaleX);
            out += ",129," + fmtNum(o.scale * o.scaleY);
        }
        if (!o.groups.empty()) {
            out += ",57,";
            for (size_t i = 0; i < o.groups.size(); i++) {
                if (i) out += ".";
                out += std::to_string(o.groups[i]);
            }
        }
        for (auto const& [key, value] : o.props) {
            out += "," + std::to_string(key) + "," + fmtNum(value);
        }
        out += ";";
    }
    return out;
}

std::vector<AiObject> validateObjects(
    std::vector<AiObject> const& input,
    ValidateOptions const& options,
    ValidateStats* stats
) {
    ValidateStats local;
    std::vector<AiObject> out;
    int cap = std::max(0, options.maxObjects);
    out.reserve(std::min<size_t>(input.size(), static_cast<size_t>(cap)));

    std::set<int> allowedProps(allowedPropKeys().begin(), allowedPropKeys().end());

    for (auto obj : input) {
        auto dropInvalid = [&]() { local.droppedInvalid++; };
        auto dropMode = [&]() { local.droppedByMode++; };

        if (obj.id < 1 || obj.id > 9999) { dropInvalid(); continue; }
        if (!std::isfinite(obj.x) || !std::isfinite(obj.y) ||
            !std::isfinite(obj.rotation) || !std::isfinite(obj.scale) ||
            !std::isfinite(obj.scaleX) || !std::isfinite(obj.scaleY)) {
            dropInvalid();
            continue;
        }
        if (obj.x < options.minX || obj.x > options.maxX ||
            obj.y < options.minY || obj.y > options.maxY) {
            dropInvalid();
            continue;
        }

        obj.rotation = clampFloat(obj.rotation, -3600.f, 3600.f);
        obj.scale = clampFloat(obj.scale, 0.05f, 10.f);
        obj.scaleX = clampFloat(obj.scaleX, 0.05f, 10.f);
        obj.scaleY = clampFloat(obj.scaleY, 0.05f, 10.f);
        obj.zLayer = static_cast<int>(clampFloat(
            static_cast<float>(obj.zLayer), -10.f, 20.f));
        obj.zOrder = static_cast<int>(clampFloat(
            static_cast<float>(obj.zOrder), -100.f, 100.f));
        obj.mainColor = static_cast<int>(clampFloat(
            static_cast<float>(obj.mainColor), 0.f, 9999.f));
        obj.detailColor = static_cast<int>(clampFloat(
            static_cast<float>(obj.detailColor), 0.f, 9999.f));

        // Groups: sane range, deduped, capped.
        {
            std::vector<int> groups;
            for (int g : obj.groups) {
                if (g < 1 || g > 9999) continue;
                if (std::find(groups.begin(), groups.end(), g) == groups.end()) {
                    groups.push_back(g);
                }
                if (groups.size() >= 10) break;
            }
            obj.groups = groups;
        }

        // Props: whitelist only, finite, sane magnitude. RGB-ish keys are
        // clamped to byte range; everything else gets a generous clamp.
        {
            std::map<int, float> props;
            for (auto const& [key, value] : obj.props) {
                if (!allowedProps.count(key)) continue;
                if (!std::isfinite(value)) continue;
                float v = value;
                if (key == 7 || key == 8 || key == 9) {
                    v = clampFloat(std::round(v), 0.f, 255.f);
                } else if (key == 23 || key == 51 || key == 71) {
                    v = clampFloat(std::round(v), 0.f, 9999.f);
                } else if (key == 35) {
                    v = clampFloat(v, 0.f, 1.f);
                } else {
                    v = clampFloat(v, -100000.f, 100000.f);
                }
                props[key] = v;
            }
            obj.props = props;
        }

        if (options.snapToGrid) {
            obj.x = snap30(obj.x);
            obj.y = snap30(obj.y);
        }

        // Mode rules.
        if (options.mode == AiMode::Ideas) {
            dropMode();
            continue;
        }
        if (options.mode == AiMode::Decor) {
            // No hazards and no triggers in decoration: a stray spike or
            // color trigger would silently change the gameplay.
            if (obj.id == 8 || isTriggerLikeId(obj.id)) { dropMode(); continue; }
        }
        if (options.mode == AiMode::Triggers) {
            // Triggers tab is for effect objects; bare blocks/spikes there
            // are almost always a model mistake. Any other ID the model
            // believes is a trigger (with or without props) is kept, the
            // existence check on the main thread has the final word.
            if ((obj.id == 1 || obj.id == 8) && obj.props.empty()) {
                dropMode();
                continue;
            }
        }

        if (static_cast<int>(out.size()) >= cap) {
            local.droppedOverCap++;
            continue;
        }
        out.push_back(obj);
        local.kept++;
    }

    if (stats) *stats = local;
    return out;
}

std::optional<std::string> extractJsonObject(std::string_view content) {
    size_t begin = content.find('{');
    if (begin == std::string_view::npos) return std::nullopt;
    size_t end = content.rfind('}');
    if (end == std::string_view::npos || end <= begin) return std::nullopt;
    return std::string(content.substr(begin, end - begin + 1));
}

std::vector<AiObject> proceduralGenerate(GenParams const& params) {
    std::vector<AiObject> out;
    if (params.mode != AiMode::Layout && params.mode != AiMode::Music) {
        return out;
    }
    const float kGroundY = 45.f;              // block/spike center on the floor (surface y=30)
    const float kSpeed = 311.58f;             // normal speed, units/sec
    float bpm = clampFloat(params.bpm, 40.f, 300.f);
    float duration = clampFloat(params.durationSec, 5.f, 600.f);
    int difficulty = std::max(0, std::min(4, params.difficulty));
    float beatDist = kSpeed * 60.f / bpm;     // units travelled per beat
    float totalDist = kSpeed * duration;
    float endX = params.startX + totalDist;
    bool music = params.mode == AiMode::Music;

    // Minimum horizontal gap between obstacle groups, by difficulty.
    // A cube jump at normal speed covers roughly 150-180 units, so the
    // gaps stay comfortably landable.
    static float const kMinGap[5] = {200.f, 180.f, 160.f, 145.f, 130.f};
    float minGap = kMinGap[difficulty];

    std::mt19937 rng(params.seed);

    auto snapX = [&](float x) { return music ? x : snap30(x); };
    auto addBlock = [&](float x, float y, float sx = 1.f, float sy = 1.f) {
        if (static_cast<int>(out.size()) >= params.maxObjects) return;
        AiObject o;
        o.id = 1; o.x = snapX(x); o.y = y; o.scaleX = sx; o.scaleY = sy;
        out.push_back(o);
    };
    auto addSpike = [&](float x, float y) {
        if (static_cast<int>(out.size()) >= params.maxObjects) return;
        AiObject o;
        o.id = 8; o.x = snapX(x); o.y = y;
        out.push_back(o);
    };

    // A few runway blocks right at the start so the section does not begin
    // in mid-air.
    for (int i = 0; i < 5; i++) {
        addBlock(params.startX - 150.f + i * 30.f, kGroundY);
    }

    float cursorBeat = 4.f; // first obstacle on beat 4 (one bar of runway)
    while (true) {
        float eventX = params.startX + cursorBeat * beatDist;
        if (eventX > endX - 120.f) break;

        int roll = static_cast<int>(rng() % 100);
        int pattern;
        if (difficulty == 0) {
            pattern = roll < 55 ? 0 : (roll < 80 ? 2 : 3);
        } else if (difficulty <= 2) {
            pattern = roll < 40 ? 0 : (roll < 60 ? 1 : (roll < 82 ? 2 : 3));
        } else {
            pattern = roll < 32 ? 0 : (roll < 58 ? 1 : (roll < 78 ? 2 : (roll < 92 ? 3 : 4)));
        }

        // Short ground segment under the event so the layout reads as
        // built blocks instead of floating spikes.
        for (int i = -2; i <= 4; i++) {
            addBlock(eventX + i * 30.f, kGroundY);
        }

        switch (pattern) {
            case 0: { // single spike
                addSpike(eventX, kGroundY);
                break;
            }
            case 1: { // double spike
                addSpike(eventX, kGroundY);
                addSpike(eventX + 30.f, kGroundY);
                break;
            }
            case 2: { // spike on a block, jump over the pair
                addBlock(eventX, kGroundY);
                addSpike(eventX, kGroundY + 30.f);
                break;
            }
            case 3: { // stairs up, then drop (spike at the bottom is mean on Easy)
                addBlock(eventX, kGroundY);
                addBlock(eventX + 30.f, kGroundY);
                addBlock(eventX + 30.f, kGroundY + 30.f);
                addBlock(eventX + 60.f, kGroundY);
                addBlock(eventX + 60.f, kGroundY + 30.f);
                addBlock(eventX + 60.f, kGroundY + 60.f);
                addBlock(eventX + 90.f, kGroundY);
                addBlock(eventX + 90.f, kGroundY + 30.f);
                addBlock(eventX + 90.f, kGroundY + 60.f);
                if (difficulty >= 2) addSpike(eventX + 150.f, kGroundY);
                break;
            }
            default: { // low floating platform to hop onto, spike where you would land
                float py = kGroundY + 30.f; // platform top at y=105, a 75-unit rise from the floor: safely jumpable
                for (int i = 0; i < 4; i++) addBlock(eventX + i * 30.f, py);
                addBlock(eventX, kGroundY);
                addBlock(eventX + 90.f, kGroundY);
                addSpike(eventX + 45.f, kGroundY);
                break;
            }
        }

        float gapBeats = std::ceil(minGap / beatDist);
        float extra = static_cast<float>(rng() % 3); // 0..2 beats of breathing room
        if (difficulty >= 4 && (rng() % 4) == 0) extra = 0.f;
        cursorBeat += std::max(1.f, gapBeats + extra);
    }

    // Finish pad: a small podium at the end of the section.
    float fx = snapX(endX);
    for (int i = 0; i < 4; i++) addBlock(fx + i * 30.f, kGroundY);

    return out;
}

float clampFloat(float v, float lo, float hi) {
    return std::max(lo, std::min(hi, v));
}

int parseIntOr(std::string const& text, int fallback) {
    try {
        size_t pos = 0;
        int v = std::stoi(text, &pos);
        (void)pos;
        return v;
    } catch (...) {
        return fallback;
    }
}

std::string trimCopy(std::string_view text) {
    size_t b = 0;
    while (b < text.size() && (text[b] == ' ' || text[b] == '\t' ||
           text[b] == '\n' || text[b] == '\r')) b++;
    size_t e = text.size();
    while (e > b && (text[e - 1] == ' ' || text[e - 1] == '\t' ||
           text[e - 1] == '\n' || text[e - 1] == '\r')) e--;
    return std::string(text.substr(b, e - b));
}

std::string truncateUtf8(std::string_view text, size_t maxBytes) {
    if (text.size() <= maxBytes) return std::string(text);
    size_t end = maxBytes;
    // Do not split a UTF-8 sequence: back up while we are on a
    // continuation byte (10xxxxxx).
    while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xC0) == 0x80) {
        end--;
    }
    return std::string(text.substr(0, end));
}

} // namespace ai_editor
