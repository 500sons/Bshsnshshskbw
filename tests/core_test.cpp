// Standalone tests for the pure AI Editor core.
// Build: g++ -std=c++20 -O1 -Wall -Wextra -Isrc tests/core_test.cpp src/core.cpp -o /tmp/core_test && /tmp/core_test
#include "core.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace ai_editor;

static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL line " << __LINE__ << ": " #cond "\n";   \
            failures++;                                                 \
        }                                                               \
    } while (0)

int main() {
    // fmtNum
    CHECK(fmtNum(0.f) == "0");
    CHECK(fmtNum(-0.f) == "0");
    CHECK(fmtNum(45.f) == "45");
    CHECK(fmtNum(45.5f) == "45.5");
    CHECK(fmtNum(0.25f) == "0.25");
    CHECK(fmtNum(18695.f) == "18695");

    // toObjectString basics
    {
        AiObject block;
        block.id = 1; block.x = 315; block.y = 45;
        CHECK(toObjectString({block}) == "1,1,2,315,3,45;");
    }
    {
        AiObject spike;
        spike.id = 8; spike.x = 450; spike.y = 45; spike.rotation = 0;
        spike.flipX = true; spike.groups = {3, 7};
        spike.props[10] = 0.5f;
        std::string s = toObjectString({spike});
        CHECK(s.find("1,8,2,450,3,45,4,1") == 0);
        CHECK(s.find(",57,3.7") != std::string::npos);
        CHECK(s.find(",10,0.5;") != std::string::npos);
    }
    {
        AiObject scaled;
        scaled.id = 1; scaled.x = 0; scaled.y = 0;
        scaled.scale = 2.f; scaled.scaleX = 1.5f;
        std::string s = toObjectString({scaled});
        CHECK(s.find(",32,2") != std::string::npos);
        CHECK(s.find(",128,3") != std::string::npos); // 2 * 1.5
        CHECK(s.find(",129,2") != std::string::npos); // 2 * 1
    }

    // validate: invalid drops
    {
        AiObject bad; bad.id = 0; bad.x = 0; bad.y = 0;
        AiObject far; far.id = 1; far.x = 1e9f; far.y = 45;
        AiObject nan = bad; nan.id = 1; nan.x = std::nan("");
        AiObject ok; ok.id = 1; ok.x = 315; ok.y = 45;
        ValidateStats st;
        auto out = validateObjects({bad, far, nan, ok},
            ValidateOptions{.mode = AiMode::Layout}, &st);
        CHECK(out.size() == 1);
        CHECK(st.droppedInvalid == 3);
    }

    // validate: decor drops spikes and triggers
    {
        AiObject spike; spike.id = 8; spike.x = 315; spike.y = 45;
        AiObject trig; trig.id = 899; trig.x = 315; trig.y = 200;
        AiObject deco; deco.id = 1; deco.x = 315; deco.y = 300;
        ValidateStats st;
        auto out = validateObjects({spike, trig, deco},
            ValidateOptions{.mode = AiMode::Decor}, &st);
        CHECK(out.size() == 1);
        CHECK(st.droppedByMode == 2);
    }

    // validate: snap + cap + prop whitelist
    {
        AiObject o; o.id = 1; o.x = 317; o.y = 47;
        o.props[999] = 123.f;  // not whitelisted
        o.props[10] = 0.5f;    // duration, whitelisted
        o.props[7] = 300.f;    // RGB clamp to 255
        auto out = validateObjects({o, o, o},
            ValidateOptions{.mode = AiMode::Layout, .snapToGrid = true, .maxObjects = 2});
        CHECK(out.size() == 2);
        CHECK(out[0].x == 330.f);
        CHECK(out[0].y == 60.f);
        CHECK(out[0].props.count(999) == 0);
        CHECK(out[0].props.at(10) == 0.5f);
        CHECK(out[0].props.at(7) == 255.f);
    }

    // extractJsonObject
    {
        auto j = extractJsonObject("Here you go:\n```json\n{\"a\":1}\n``` done");
        CHECK(j.has_value());
        CHECK(j.value() == "{\"a\":1}");
        CHECK(!extractJsonObject("no json here").has_value());
        CHECK(!extractJsonObject("").has_value());
    }

    // procedural generator: music mode lands obstacles on beats
    {
        GenParams p;
        p.mode = AiMode::Music; p.startX = 450; p.durationSec = 30;
        p.bpm = 140; p.difficulty = 2; p.seed = 42; p.maxObjects = 5000;
        auto objs = proceduralGenerate(p);
        CHECK(!objs.empty());
        CHECK(objs.size() <= 5000);
        bool anySpike = false;
        bool allOnGroundish = true;
        for (auto const& o : objs) {
            if (o.id == 8) anySpike = true;
            if (o.y < 30.f || o.y > 200.f) allOnGroundish = false;
            if (!(o.x >= 250.f && o.x < 450.f + 311.58f * 30.f + 600.f)) {
                allOnGroundish = false;
            }
        }
        CHECK(anySpike);
        CHECK(allOnGroundish);
        // determinism with same seed
        auto objs2 = proceduralGenerate(p);
        CHECK(objs == objs2);
        // different seed -> different layout (almost surely)
        p.seed = 43;
        auto objs3 = proceduralGenerate(p);
        CHECK(!(objs == objs3));
    }

    // procedural generator: layout snaps to grid, respects cap
    {
        GenParams p;
        p.mode = AiMode::Layout; p.startX = 600; p.durationSec = 10;
        p.bpm = 140; p.difficulty = 1; p.seed = 7; p.maxObjects = 60;
        auto objs = proceduralGenerate(p);
        CHECK(objs.size() <= 60);
        bool snapped = true;
        for (auto const& o : objs) {
            if (std::fmod(std::fabs(o.x), 30.f) > 0.001f) snapped = false;
        }
        CHECK(snapped);
    }

    // procedural: decor mode generates nothing
    {
        GenParams p;
        p.mode = AiMode::Decor; p.startX = 450; p.durationSec = 30;
        p.bpm = 140; p.difficulty = 1; p.seed = 1; p.maxObjects = 100;
        CHECK(proceduralGenerate(p).empty());
    }

    // parseIntOr / trim / truncate
    CHECK(parseIntOr("140", 0) == 140);
    CHECK(parseIntOr("abc", 7) == 7);
    CHECK(parseIntOr("", 7) == 7);
    CHECK(trimCopy("  hi \n") == "hi");
    {
        // 2-byte UTF-8 chars: "é" x10 = 20 bytes, truncate to 7 -> 3 chars = 6 bytes
        std::string s;
        for (int i = 0; i < 10; i++) s += "\xC3\xA9";
        std::string t = truncateUtf8(s, 7);
        CHECK(t.size() == 6);
    }

    if (failures == 0) {
        std::cout << "ALL CORE TESTS PASSED\n";
        return 0;
    }
    std::cerr << failures << " FAILURES\n";
    return 1;
}
