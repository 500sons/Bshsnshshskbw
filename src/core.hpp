#pragma once
// Pure (Geode-free) core of AI Editor: object model, validation, GD object
// string building and the offline procedural generator. Keeping this file
// free of Geode headers lets the logic be unit-tested with plain g++
// (see tests/core_test.cpp).
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace ai_editor {

enum class AiMode {
    Layout = 0,   // playable gameplay
    Decor = 1,    // decoration only, no hazards
    Music = 2,    // gameplay synced to BPM / song
    Triggers = 3, // color/move/pulse/etc. effects
    Ideas = 4,    // text advice only, nothing is placed
};

std::string modeName(AiMode mode);
std::string modeTabLabel(AiMode mode);
std::vector<std::string> const& difficultyNames();

// One object the AI (or the offline generator) wants to place.
// Field letters match the JSON contract in the system prompt:
//   id, x, y, r (rotation), s (uniform scale), sx/sy (extra scale),
//   fx/fy (flips), zl (z-layer), zo (z-order), c1/c2 (color channels),
//   g (groups), pNN (raw GD property NN, e.g. p10 = duration).
struct AiObject {
    int id = 1;
    float x = 0.f;
    float y = 0.f;
    float rotation = 0.f;
    float scale = 1.f;
    float scaleX = 1.f;
    float scaleY = 1.f;
    bool flipX = false;
    bool flipY = false;
    int zLayer = 0;
    int zOrder = 0;
    int mainColor = 0;   // GD key 21, 0 = object default
    int detailColor = 0; // GD key 22, 0 = object default
    std::vector<int> groups;                 // GD key 57, dot-separated
    std::map<int, float> props;              // whitelisted raw GD keys

    bool operator==(AiObject const& o) const {
        return id == o.id && x == o.x && y == o.y && rotation == o.rotation &&
               scale == o.scale && scaleX == o.scaleX && scaleY == o.scaleY &&
               flipX == o.flipX && flipY == o.flipY && zLayer == o.zLayer &&
               zOrder == o.zOrder && mainColor == o.mainColor &&
               detailColor == o.detailColor && groups == o.groups && props == o.props;
    }
};

// Raw GD level-string property keys the AI is allowed to set on triggers
// and special objects. Everything else is dropped by the validator.
std::vector<int> const& allowedPropKeys();

// Format a float the way GD writes it: no trailing zeros, no "-0",
// no exponent notation for editor-sized numbers.
std::string fmtNum(float v);
std::string fmtNum(double v);

// GD level string for a batch of objects: "1,id,2,x,3,y,...;1,id,...;"
// Key reference (GD 2.2): 1 id, 2 x, 3 y, 4 flipX, 5 flipY, 6 rotation,
// 21 main color channel, 22 detail color channel, 24 z-layer, 25 z-order,
// 32 uniform scale, 57 groups ("1.2.3"), 128 scaleX, 129 scaleY.
std::string toObjectString(std::vector<AiObject> const& objects);

struct ValidateOptions {
    AiMode mode = AiMode::Layout;
    bool snapToGrid = false;      // snap x/y to the 30-unit editor grid
    int maxObjects = 500;         // hard cap per generation
    float minX = -600.f;
    float maxX = 400000.f;
    float minY = -300.f;
    float maxY = 6000.f;
};

struct ValidateStats {
    int kept = 0;
    int droppedInvalid = 0;
    int droppedByMode = 0;
    int droppedOverCap = 0;
};

// Filters AI output: finite numbers, sane ranges, existing editor limits,
// mode rules (e.g. no spikes in Decor mode). Existence of the object ID
// itself is checked separately on the main thread (GameObject::createWithKey).
std::vector<AiObject> validateObjects(
    std::vector<AiObject> const& input,
    ValidateOptions const& options,
    ValidateStats* stats = nullptr
);

// Extract the outermost {...} JSON object from a model reply that may be
// wrapped in markdown fences or surrounded by prose.
std::optional<std::string> extractJsonObject(std::string_view content);

struct GenParams {
    AiMode mode = AiMode::Music; // Layout or Music (others return empty-ish)
    float startX = 450.f;        // x where the generated part begins
    float durationSec = 60.f;    // song/section length in seconds
    float bpm = 140.f;
    int difficulty = 1;          // 0..4 = Easy..Demon
    uint32_t seed = 1;
    int maxObjects = 500;
};

// Offline procedural generator: a playable cube layout. In Music mode every
// obstacle group lands exactly on a beat (x = startX + beat * speed * 60/BPM,
// normal speed = 311.58 units/sec), so it syncs with any song whose BPM and
// length the user entered. In Layout mode obstacles snap to the 30 grid.
std::vector<AiObject> proceduralGenerate(GenParams const& params);

// Small helpers shared by the UI layer.
float clampFloat(float v, float lo, float hi);
int parseIntOr(std::string const& text, int fallback);
std::string trimCopy(std::string_view text);
std::string truncateUtf8(std::string_view text, size_t maxBytes);

} // namespace ai_editor
