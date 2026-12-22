#pragma once
// ============================================================================
//  AI EDITOR — embedded xKiro credentials (by Danik)
//
//  The API key lives HERE in the code on purpose (not in mod settings).
//  To rotate it later: create a new key on xkiro.com, replace the string
//  below, rebuild the mod, and revoke the old key in the xKiro dashboard.
//
//  WARNING: anyone who has the compiled .geode file can extract this key.
//  Treat your own builds as private, and reset the key before sharing the
//  .geode publicly (or switch to a per-user key in mod settings later).
// ============================================================================

namespace ai_editor_secret {

// xKiro API key (Bearer token for https://api.xkiro.com/v1/chat/completions)
inline constexpr char const* kApiKey =
    "sk-xt-29e928165902a255a0868e88c343fb86d96429afa4e3a0fe";

// OpenAI-compatible endpoint. Docs: https://docs.xkiro.com/api/chat-completions/
inline constexpr char const* kApiUrl =
    "https://api.xkiro.com/v1/chat/completions";

// Primary model requested by Danik. If the request fails for any reason
// (unknown model, quota, timeout, malformed answer) the mod automatically
// retries once with the fallback model below.
inline constexpr char const* kPrimaryModel = "meta/muse-ember-1.1:free";
inline constexpr char const* kFallbackModel = "qwen/qwen3.5-flash:free";

} // namespace ai_editor_secret
