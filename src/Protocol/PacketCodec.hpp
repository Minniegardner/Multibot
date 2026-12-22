#pragma once

#include "../Core/Common.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace mb
{
namespace proto
{
constexpr int kNetMessageServerHello = 1;
constexpr int kNetMessageGenericText = 2;
constexpr int kNetMessageGameMessage = 3;
constexpr int kNetMessageGamePacket = 4;

constexpr int kGamePacketState = 0;
constexpr int kGamePacketCallFunction = 1;
constexpr int kGamePacketPingReply = 21;
constexpr int kGamePacketPingRequest = 22;

constexpr std::uint32_t kGamePacketFlagExtended = 0x8;
constexpr int kPlatformWindows = 0;
}

enum class VariantKind
{
    None,
    Float,
    String,
    Vec2,
    Vec3,
    UInt,
    Int,
    Other
};

struct Variant
{
    VariantKind kind = VariantKind::None;
    std::uint8_t wireType = 0;
    std::int64_t signedValue = 0;
    std::uint64_t unsignedValue = 0;
    float f1 = 0.0f;
    float f2 = 0.0f;
    float f3 = 0.0f;
    std::string text;

    std::int32_t GetInt() const;
    std::uint32_t GetUInt() const;
    float GetFloat() const;
    const std::string& GetString() const;
};

struct ParsedPacket
{
    int msgType = 0;
    std::string text;

    bool hasGameHeader = false;
    std::uint8_t gamePacketType = 0;
    std::int32_t gamePacketType32 = 0;
    std::uint32_t flags = 0;
    std::int32_t netId = 0;
    std::int32_t characterState = 0;
    std::int32_t plantingTree = 0;
    std::int32_t punchX = 0;
    std::int32_t punchY = 0;
    float x = 0.0f;
    float y = 0.0f;
    float xSpeed = 0.0f;
    float ySpeed = 0.0f;

    bool isCallFunction = false;
    std::string functionName;
    std::vector<Variant> variants;
    std::size_t extendedOffset = 0;
    std::uint32_t extendedSize = 0;
};

bool ParseServerPacket(const std::uint8_t* data, std::size_t size, ParsedPacket& out);
bool ParseVariantList(const std::uint8_t* data, std::size_t size, std::vector<Variant>& out, std::size_t maxElements = 64);

std::vector<std::uint8_t> BuildTextPacket(int msgType, const std::string& text);
std::vector<std::uint8_t> BuildStatePacket(std::int32_t netId, std::int32_t characterState, float x, float y, float xSpeed, float ySpeed, std::int32_t punchX = 0, std::int32_t punchY = 0);
std::vector<std::uint8_t> BuildPingPacket(std::uint32_t nonce, std::int32_t netId = 0);

std::string BuildEnterGameText();
std::string BuildJoinRequestText(const std::string& worldName);
std::string BuildChatText(const std::string& message);
std::string BuildWorldButtonText(const std::string& button);

std::string FindTextField(const std::string& text, const std::string& key);
bool TextContainsLine(const std::string& text, const std::string& needle);
std::string NormalizeStrippedText(const std::string& text);

template <typename T>
inline T ReadLE(const std::uint8_t* p)
{
    T value{};
    std::memcpy(&value, p, sizeof(T));
    return value;
}

template <typename T>
inline void WriteLE(std::uint8_t* p, T value)
{
    std::memcpy(p, &value, sizeof(T));
}
}
