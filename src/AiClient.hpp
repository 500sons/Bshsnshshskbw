#pragma once
#include "core.hpp"

#include <Geode/Geode.hpp>
#include <Geode/utils/web.hpp>
#include <matjson.hpp>
#include <string>
#include <vector>

namespace ai_editor {

// Everything the popup collected for one generation request.
struct AiRequestData {
    AiMode mode = AiMode::Layout;
    std::string prompt;          // user text (any language)
    int difficulty = 1;          // 0..4
    float bpm = 140.f;
    float durationSec = 60.f;
    float startX = 450.f;
    bool webSearch = false;      // let xKiro search the web (music lookup)
    int maxObjects = 500;

    // Editor context, pre-formatted by the popup.
    std::string levelName;
    std::string songInfo;        // "official track 3" / "Newgrounds song 12345" / "none set"
    std::string boundsInfo;      // existing level extents
    std::string selectionInfo;   // selected objects summary (may be empty)
};

struct AiParsedReply {
    bool ok = false;
    std::string error;                    // human-readable, shown in the popup
    std::string reply;                    // model's short text for the status area
    std::vector<AiObject> objects;        // raw objects, NOT validated yet
    bool hasJson = false;                 // reply contained the JSON contract
};

// --- Prompt building --------------------------------------------------------
std::string buildSystemPrompt(AiMode mode);
std::string buildUserPrompt(AiRequestData const& req);

// --- Request building -------------------------------------------------------
matjson::Value buildRequestBody(std::string const& model, AiRequestData const& req);

// --- Response parsing -------------------------------------------------------
// Parses a 2xx chat-completions response. Never throws on bad model output:
// failures come back as { ok=false, error=... } so the popup can retry with
// the fallback model.
AiParsedReply parseChatResponse(matjson::Value const& root, AiMode mode);

// Extracts a readable error message from a non-2xx xKiro error body.
std::string extractApiError(matjson::Value const& root, std::string const& rawBody, int code);

} // namespace ai_editor
