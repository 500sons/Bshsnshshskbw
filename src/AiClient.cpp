#include "AiClient.hpp"

#include <cmath>
#include <sstream>

namespace ai_editor {

namespace {

// matjson helpers ------------------------------------------------------------
template <typename T>
T jget(matjson::Value const& v, std::string_view key, T fallback) {
    if (!v.isObject() || !v.contains(key)) return fallback;
    return v.get<T>(key).unwrapOr(std::move(fallback));
}

bool jhas(matjson::Value const& v, std::string_view key) {
    return v.isObject() && v.contains(key);
}

std::string contentToString(matjson::Value const& content) {
    if (content.isString()) {
        return content.asString().unwrapOr("");
    }
    if (content.isArray()) {
        std::string out;
        auto arr = content.asArray().unwrapOr(std::vector<matjson::Value>{});
        for (auto const& part : arr) {
            out += jget(part, "text", std::string(""));
            if (out.empty()) out += jget(part, "content", std::string(""));
        }
        return out;
    }
    return "";
}

AiObject parseAiObject(matjson::Value const& o) {
    AiObject a;
    a.id = static_cast<int>(jget<int64_t>(o, "id", 1));
    a.x = static_cast<float>(jget<double>(o, "x", 0.0));
    a.y = static_cast<float>(jget<double>(o, "y", 0.0));
    a.rotation = static_cast<float>(jget<double>(o, "r", jget<double>(o, "rotation", 0.0)));
    a.scale = static_cast<float>(jget<double>(o, "s", jget<double>(o, "scale", 1.0)));
    a.scaleX = static_cast<float>(jget<double>(o, "sx", 1.0));
    a.scaleY = static_cast<float>(jget<double>(o, "sy", 1.0));
    a.flipX = jget<double>(o, "fx", 0.0) != 0.0 || jget<bool>(o, "flipX", false);
    a.flipY = jget<double>(o, "fy", 0.0) != 0.0 || jget<bool>(o, "flipY", false);
    a.zLayer = static_cast<int>(jget<int64_t>(o, "zl", jget<int64_t>(o, "zLayer", 0)));
    a.zOrder = static_cast<int>(jget<int64_t>(o, "zo", jget<int64_t>(o, "zOrder", 0)));
    a.mainColor = static_cast<int>(jget<int64_t>(o, "c1", jget<int64_t>(o, "mainColor", 0)));
    a.detailColor = static_cast<int>(jget<int64_t>(o, "c2", jget<int64_t>(o, "detailColor", 0)));

    // groups: "g" or "groups", array of ints
    for (auto const* key : {"g", "groups"}) {
        if (!jhas(o, key)) continue;
        auto arr = o.get<std::vector<matjson::Value>>(key).unwrapOr(
            std::vector<matjson::Value>{});
        for (auto const& gv : arr) {
            auto gi = gv.asInt().unwrapOr(0);
            if (gi > 0) a.groups.push_back(static_cast<int>(gi));
        }
        break;
    }

    // Flat trigger/property fields: "p7", "p10", "p23", ...
    for (int key : allowedPropKeys()) {
        std::string field = "p" + std::to_string(key);
        if (jhas(o, field)) {
            a.props[key] = static_cast<float>(jget<double>(o, field, 0.0));
        }
    }
    return a;
}

std::string modeRules(AiMode mode) {
    switch (mode) {
        case AiMode::Layout:
            return
                "MODE=LAYOUT. Build PLAYABLE cube gameplay (add ship/ball/etc. portals only if the "
                "prompt asks for them). Rules: leave the first ~150 units at startX empty as a runway. "
                "Single spikes on the ground are 30 units tall (center y=45). A normal cube jump clears "
                "about 150-180 units horizontally and about 3 blocks (90 units) vertically at normal speed, "
                "so keep obstacle groups at least 160 units apart and never require a jump higher than 3 blocks. "
                "Double spikes (two spikes 30 apart) are for Hard+. Build stairs from single blocks. "
                "End the section with a flat landing of plain blocks. Prefer repeating simple patterns over chaos.";
        case AiMode::Decor:
            return
                "MODE=DECOR. Add ONLY decoration around the given structure/area. STRICTLY FORBIDDEN: spikes, "
                "hazards, portals, pads, orbs, and all trigger objects (no IDs 899-925, 1006). Decoration must not "
                "block the player's path: keep the corridor the player runs through (roughly ground level up to "
                "~120 units above the surface the structure sits on) free of solid-looking pieces, put background "
                "pieces far behind with zl negative (-5..-1), and add foreground glow/detail with zl 3..11. "
                "Reuse colors/style of the selection. Think: pillars, arches, hanging chains, glow outlines, "
                "background shapes, floor detail under blocks.";
        case AiMode::Music:
            return
                "MODE=MUSIC. Build a cube layout SYNCED TO THE BEAT of the song described. The user gives BPM and "
                "duration; normal speed is 311.58 units/sec, so one beat = 311.58 * 60 / BPM units. Place every "
                "obstacle group's first object EXACTLY on a beat: x = startX + beat * (311.58*60/BPM), for integer "
                "beats 0,1,2,... Leave beat 0-3 as a runway, put single spikes on strong beats, double spikes or "
                "block+spike combos on later beats for harder difficulties, and end on a clean landing on the last "
                "beat. Do NOT snap x to the 30 grid if it would move objects off the beat; beat positions win. "
                "Y positions still snap: ground objects y=45, one block up y=75, platform rows y=105/135.";
        case AiMode::Triggers:
            return
                "MODE=TRIGGERS. Create ONLY trigger/effect objects (color 899, opacity 900, move 901, pulse 902, "
                "rotate 903, follow, shake, spawn/toggle... use trigger IDs you are sure exist in GD 2.2). "
                "Place triggers ABOVE the structure (~120 units above its top) spread along its X range so they "
                "fire in sequence as the player advances. Use groups: put targets in group 1 (or a fresh group "
                "50+) via \"g\":[1] and aim with p51. Color/pulse triggers: p23 target color channel (use 950+ "
                "for fresh channels so the level's own colors are untouched), p7/p8/p9 RGB, p10 duration, p17=1 "
                "blending, p35 opacity. Move triggers: p28/p29 offsets, p10 duration. Keep durations musical "
                "(multiples of a beat if BPM is given).";
        case AiMode::Ideas:
            return
                "MODE=IDEAS. Do NOT return objects. In \"reply\" give concrete, actionable level-design advice in "
                "the user's language: what to build next, decoration ideas with specific object types, color "
                "palette hex values, sync tips for the BPM, difficulty curve notes. Use short paragraphs or a "
                "numbered list. Return {\"reply\":\"...\",\"objects\":[]}.";
    }
    return "";
}

} // namespace

std::string buildSystemPrompt(AiMode mode) {
    std::string s =
        "You are AI Editor, an assistant inside the Geometry Dash 2.2091 level editor. "
        "You output objects that a mod will place into the editor exactly as you describe them.\n\n"
        "OUTPUT FORMAT - CRITICAL: respond with ONE raw JSON object and nothing else (no markdown fences, "
        "no commentary before or after):\n"
        "{\"reply\":\"<1-2 short sentences in the user's language>\",\"objects\":[ ... ]}\n"
        "Each object: {\"id\":int,\"x\":float,\"y\":float,\"r\":rotation degrees,\"s\":uniform scale,"
        "\"sx\":extra scaleX,\"sy\":extra scaleY,\"fx\":0/1 flipX,\"fy\":0/1 flipY,\"zl\":z-layer,"
        "\"zo\":z-order,\"c1\":main color channel,\"c2\":detail color channel,\"g\":[group ids],"
        "\"p7\":red,\"p8\":green,\"p9\":blue,\"p10\":duration,\"p17\":blending,\"p23\":target color channel,"
        "\"p28\":moveOffX,\"p29\":moveOffY,\"p35\":opacity,\"p45\":fadeIn,\"p46\":hold,\"p47\":fadeOut,"
        "\"p51\":target group}\n"
        "Omit optional fields when they are 0/1/default. Maximum ~400 objects.\n\n"
        "COORDINATES (GD editor units): X grows right, Y grows up. 1 block = 30 units. The floor surface is "
        "y=30, so a block or spike standing on the floor has center y=45; stacked rows are y=75,105,135... "
        "Rotation 0 = upright, positive = clockwise. z-layer: negative = background, 0 = default, "
        "3/5/7/9/11 = foreground layers T1-T4.\n\n"
        "OBJECT IDs: use IDs you are certain exist in Geometry Dash 2.2. Safe basics: 1 = basic block, "
        "8 = spike. The mod checks every ID against the game and silently drops unknown IDs, so never invent "
        "IDs. Reuse IDs that appear in the CONTEXT/selection - those definitely exist and match the level style. "
        "For decoration prefer common deco objects whose IDs you know well (glow pieces, outlines, chains, "
        "pillars, saws/gears) and vary rotation/scale/z-layer/color channels instead of exotic IDs.\n\n";
    s += modeRules(mode);
    s += "\n\nQuality bar: coherent, musical, playable. Fewer, well-placed objects beat spam.";
    return s;
}

std::string buildUserPrompt(AiRequestData const& req) {
    std::ostringstream ss;
    ss << "MODE: " << modeName(req.mode) << "\n";
    ss << "USER REQUEST: " << (req.prompt.empty() ? "(no text - use the mode defaults)" : req.prompt) << "\n";
    ss << "Difficulty: " << difficultyNames().at(
        std::max(0, std::min(4, req.difficulty))) << "\n";
    ss << "startX (first X of the new section): " << fmtNum(req.startX) << "\n";
    ss << "Level name: " << (req.levelName.empty() ? "(untitled)" : req.levelName) << "\n";
    ss << "Song in level: " << req.songInfo << "\n";
    ss << "BPM: " << fmtNum(req.bpm) << ", section length: " << fmtNum(req.durationSec) << " sec\n";
    if (req.mode == AiMode::Music) {
        double beatSec = 60.0 / std::max(1.f, req.bpm);
        double beatDist = 311.58 * beatSec;
        ss << "Beat = " << fmtNum(static_cast<float>(beatSec)) << " sec = "
           << fmtNum(static_cast<float>(beatDist)) << " units at normal speed. "
           << "Total beats: " << fmtNum(static_cast<float>(req.durationSec / beatSec)) << ". "
           << "Beat positions: x = " << fmtNum(req.startX) << " + beat*" << fmtNum(static_cast<float>(beatDist)) << "\n";
    }
    if (!req.boundsInfo.empty()) ss << "Existing level: " << req.boundsInfo << "\n";
    if (!req.selectionInfo.empty()) {
        ss << "SELECTION (decorate/answer around this):\n" << req.selectionInfo << "\n";
    }
    ss << "Object budget: at most " << req.maxObjects << " objects. Return only the JSON now.";
    return ss.str();
}

matjson::Value buildRequestBody(std::string const& model, AiRequestData const& req) {
    auto systemMsg = matjson::makeObject({
        {"role", matjson::Value("system")},
        {"content", matjson::Value(buildSystemPrompt(req.mode))},
    });
    auto userMsg = matjson::makeObject({
        {"role", matjson::Value("user")},
        {"content", matjson::Value(buildUserPrompt(req))},
    });
    std::vector<matjson::Value> messages;
    messages.push_back(systemMsg);
    messages.push_back(userMsg);

    int maxTokens = req.mode == AiMode::Ideas ? 2048 : 8192;
    auto body = matjson::makeObject({
        {"model", matjson::Value(model)},
        {"messages", matjson::Value(messages)},
        {"max_tokens", matjson::Value(maxTokens)},
        {"stream", matjson::Value(false)},
    });
    if (req.webSearch) {
        body.set("web_search", matjson::makeObject({
            {"enable", matjson::Value(true)},
            {"count", matjson::Value(5)},
        }));
    }
    return body;
}

AiParsedReply parseChatResponse(matjson::Value const& root, AiMode mode) {
    AiParsedReply result;

    if (!root.isObject()) {
        result.error = "AI returned a malformed response.";
        return result;
    }
    if (root.contains("error")) {
        result.error = extractApiError(root["error"], "", 0);
        if (result.error.empty()) result.error = "AI API returned an error.";
        return result;
    }

    auto choices = root.get<std::vector<matjson::Value>>("choices")
        .unwrapOr(std::vector<matjson::Value>{});
    if (choices.empty()) {
        result.error = "AI returned no choices (empty answer).";
        return result;
    }

    std::string content = contentToString(choices[0]["message"]["content"]);
    if (content.empty()) {
        // Some providers pipe the text through "text" instead of message parts.
        content = jget(choices[0], "text", std::string(""));
    }
    if (content.empty()) {
        result.error = "AI answer was empty.";
        return result;
    }

    auto jsonText = extractJsonObject(content);
    if (!jsonText) {
        if (mode == AiMode::Ideas) {
            result.ok = true;
            result.reply = trimCopy(content);
            return result;
        }
        result.error = "Model did not return the JSON format.";
        result.reply = truncateUtf8(trimCopy(content), 300);
        return result;
    }

    auto parsed = matjson::parse(*jsonText);
    if (!parsed) {
        result.error = "Could not parse the model's JSON.";
        return result;
    }
    matjson::Value obj = parsed.unwrap();
    result.hasJson = true;
    result.reply = trimCopy(jget(obj, "reply", std::string("")));

    if (obj.contains("objects")) {
        auto arr = obj.get<std::vector<matjson::Value>>("objects")
            .unwrapOr(std::vector<matjson::Value>{});
        result.objects.reserve(arr.size());
        for (auto const& entry : arr) {
            if (!entry.isObject()) continue;
            result.objects.push_back(parseAiObject(entry));
        }
    }
    result.ok = true;
    return result;
}

std::string extractApiError(matjson::Value const& root, std::string const& rawBody, int code) {
    std::string msg;
    if (root.isObject()) {
        if (root.contains("error") && root["error"].isObject()) {
            msg = jget(root["error"], "message", std::string(""));
        } else {
            msg = jget(root, "message", std::string(""));
        }
    }
    if (msg.empty() && !rawBody.empty()) {
        auto parsed = matjson::parse(rawBody);
        if (parsed && parsed.unwrap().isObject()) {
            matjson::Value p = parsed.unwrap();
            if (p.contains("error") && p["error"].isObject()) {
                msg = jget(p["error"], "message", std::string(""));
            }
        }
    }
    if (msg.empty()) return "";
    std::string prefix = code > 0 ? ("HTTP " + std::to_string(code) + ": ") : "";
    return prefix + truncateUtf8(msg, 220);
}

} // namespace ai_editor
