#include "GuestAuth.hpp"

#include "../Core/Encoding.hpp"

namespace mb
{
namespace
{
std::string Hex32(std::uint64_t a, std::uint64_t b)
{
    static const char* hex = "0123456789abcdef";
    std::string out;
    out.reserve(32);
    auto append = [&](std::uint64_t v)
    {
        for (int i = 60; i >= 0; i -= 4) out.push_back(hex[(v >> i) & 0xF]);
    };
    append(a);
    append(b);
    return out;
}

std::uint64_t SplitMix64(std::uint64_t x)
{
    x += 0x9E3779B97F4A7C15ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull;
    x = (x ^ (x >> 27)) * 0x94D049BB133111EBull;
    return x ^ (x >> 31);
}
}

GuestIdentity MakeGuestIdentity(std::uint32_t botId, std::uint32_t namespaceTag)
{
    GuestIdentity id;
    id.botId = botId;
    std::ostringstream base;
    base << "M" << std::setw(5) << std::setfill('0') << (botId % 100000);
    id.guestBase = base.str();
    std::ostringstream mac;
    mac << "02:42:" << std::hex << std::setfill('0') << std::setw(2) << ((namespaceTag >> 8) & 0xFF)
        << ":" << std::setw(2) << (namespaceTag & 0xFF)
        << ":" << std::setw(2) << ((botId >> 8) & 0xFF)
        << ":" << std::setw(2) << (botId & 0xFF);
    id.mac = mac.str();
    const std::uint64_t mixed = (static_cast<std::uint64_t>(namespaceTag) << 32) ^ static_cast<std::uint64_t>(botId);
    id.rid = Hex32(SplitMix64(mixed ^ 0xA5A5A5A5ull), SplitMix64(mixed * 0x9E3779B1ull + 7));
    id.displayPlaceholder = id.guestBase;
    return id;
}

std::string BuildGuestTokenPayload(const GuestIdentity& identity, const AuthConfig& auth)
{
    std::string loginInfo;
    loginInfo += "tankIDName|" + identity.guestBase + "\n";
    loginInfo += "requestedName|" + identity.guestBase + "\n";
    loginInfo += "platformID|" + std::to_string(auth.platform_id) + "\n";
    loginInfo += "mac|" + identity.mac + "\n";
    loginInfo += "rid|" + identity.rid + "\n";
    loginInfo += "protocol|" + std::to_string(auth.protocol) + "\n";
    loginInfo += "game_version|" + auth.game_version + "\n";
    std::string decoded;
    decoded += "version=3&platform=" + std::to_string(auth.platform_id);
    decoded += "&loginInfo=" + loginInfo;
    decoded += "&growID=" + identity.guestBase;
    decoded += "&password=&has_reg=0";
    return decoded;
}

std::string BuildMasterLoginText(const GuestIdentity& identity, const AuthConfig& auth)
{
    std::string decoded = BuildGuestTokenPayload(identity, auth);
    std::string token = Base64Encode(decoded);
    std::string text;
    text += "protocol|" + std::to_string(auth.protocol) + "\n";
    text += "game_version|" + auth.game_version + "\n";
    text += "platformID|" + std::to_string(auth.platform_id) + "\n";
    text += "mac|" + identity.mac + "\n";
    text += "requestedName|" + identity.guestBase + "\n";
    text += "ltoken|" + token + "\n";
    return text;
}

std::string BuildGameLoginText(const GuestIdentity& identity, const AuthConfig& auth, std::uint32_t token, std::uint32_t uid, std::uint32_t logonMode)
{
    std::string text;
    text += "protocol|" + std::to_string(auth.protocol) + "\n";
    text += "game_version|" + auth.game_version + "\n";
    text += "platformID|" + std::to_string(auth.platform_id) + "\n";
    text += "mac|" + identity.mac + "\n";
    text += "rid|" + identity.rid + "\n";
    text += "requestedName|" + identity.guestBase + "\n";
    text += "tankIDName|" + identity.guestBase + "\n";
    text += "token|" + std::to_string(token) + "\n";
    text += "user|" + std::to_string(uid) + "\n";
    text += "lmode|" + std::to_string(logonMode) + "\n";
    return text;
}

std::string BuildGameRedirectLoginText(const GuestIdentity& identity, const AuthConfig& auth, std::uint32_t token, std::uint32_t uid, std::uint32_t logonMode, const std::string& doorId)
{
    std::string text = BuildGameLoginText(identity, auth, token, uid, logonMode);
    if (!doorId.empty()) text += "doorID|" + doorId + "\n";
    return text;
}
}
