#include "PacketCodec.hpp"

#include <cstring>

namespace mb
{
std::int32_t Variant::GetInt() const
{
    switch (kind)
    {
    case VariantKind::Int: return static_cast<std::int32_t>(signedValue);
    case VariantKind::UInt: return static_cast<std::int32_t>(static_cast<std::uint32_t>(unsignedValue));
    case VariantKind::Float: return static_cast<std::int32_t>(f1);
    default: return 0;
    }
}

std::uint32_t Variant::GetUInt() const
{
    switch (kind)
    {
    case VariantKind::UInt: return static_cast<std::uint32_t>(unsignedValue);
    case VariantKind::Int: return static_cast<std::uint32_t>(static_cast<std::int32_t>(signedValue));
    case VariantKind::Float: return static_cast<std::uint32_t>(f1);
    default: return 0;
    }
}

float Variant::GetFloat() const
{
    return kind == VariantKind::Float ? f1 : 0.0f;
}

const std::string& Variant::GetString() const
{
    static const std::string empty;
    return kind == VariantKind::String ? text : empty;
}

bool ParseVariantList(const std::uint8_t* data, std::size_t size, std::vector<Variant>& out, std::size_t maxElements)
{
    out.clear();
    if (!data || size < 1) return false;
    std::size_t count = data[0];
    if (count > maxElements) count = maxElements;
    std::size_t pos = 1;
    for (std::size_t i = 0; i < count; ++i)
    {
        if (pos + 2 > size) break;
        ++pos;
        std::uint8_t type = data[pos++];
        Variant v;
        v.wireType = type;
        switch (type)
        {
        case 1:
            if (pos + 4 > size) return false;
            v.kind = VariantKind::Float;
            v.f1 = ReadLE<float>(data + pos);
            pos += 4;
            break;
        case 2:
        {
            if (pos + 4 > size) return false;
            std::uint32_t len = ReadLE<std::uint32_t>(data + pos);
            pos += 4;
            if (len > size - pos) return false;
            v.kind = VariantKind::String;
            v.text.assign(reinterpret_cast<const char*>(data + pos), len);
            pos += len;
            break;
        }
        case 3:
            if (pos + 8 > size) return false;
            v.kind = VariantKind::Vec2;
            v.f1 = ReadLE<float>(data + pos);
            v.f2 = ReadLE<float>(data + pos + 4);
            pos += 8;
            break;
        case 4:
            if (pos + 12 > size) return false;
            v.kind = VariantKind::Vec3;
            v.f1 = ReadLE<float>(data + pos);
            v.f2 = ReadLE<float>(data + pos + 4);
            v.f3 = ReadLE<float>(data + pos + 8);
            pos += 12;
            break;
        case 5:
            if (pos + 4 > size) return false;
            v.kind = VariantKind::UInt;
            v.unsignedValue = ReadLE<std::uint32_t>(data + pos);
            pos += 4;
            break;
        case 9:
            if (pos + 4 > size) return false;
            v.kind = VariantKind::Int;
            v.signedValue = ReadLE<std::int32_t>(data + pos);
            pos += 4;
            break;
        default:
            v.kind = VariantKind::Other;
            out.push_back(std::move(v));
            return true;
        }
        out.push_back(std::move(v));
    }
    return true;
}

bool ParseServerPacket(const std::uint8_t* data, std::size_t size, ParsedPacket& out)
{
    out = ParsedPacket{};
    if (!data || size < 4) return false;
    out.msgType = static_cast<int>(ReadLE<std::uint32_t>(data));
    if (out.msgType == proto::kNetMessageGenericText || out.msgType == proto::kNetMessageGameMessage)
    {
        if (size <= 4) return true;
        std::size_t length = size - 4;
        const char* begin = reinterpret_cast<const char*>(data + 4);
        std::size_t textLen = 0;
        while (textLen < length && begin[textLen] != '\0') ++textLen;
        out.text.assign(begin, textLen);
        return true;
    }
    if (out.msgType == proto::kNetMessageServerHello)
    {
        return true;
    }
    if (out.msgType != proto::kNetMessageGamePacket) return true;
    if (size < 60) return false;
    out.hasGameHeader = true;
    out.gamePacketType = data[4];
    out.gamePacketType32 = ReadLE<std::int32_t>(data + 4);
    out.netId = ReadLE<std::int32_t>(data + 8);
    out.flags = ReadLE<std::uint32_t>(data + 16);
    out.characterState = ReadLE<std::int32_t>(data + 16);
    out.plantingTree = ReadLE<std::int32_t>(data + 24);
    out.x = ReadLE<float>(data + 28);
    out.y = ReadLE<float>(data + 32);
    out.xSpeed = ReadLE<float>(data + 36);
    out.ySpeed = ReadLE<float>(data + 40);
    out.punchX = ReadLE<std::int32_t>(data + 48);
    out.punchY = ReadLE<std::int32_t>(data + 52);
    out.extendedOffset = 60;
    if (size >= 60) out.extendedSize = ReadLE<std::uint32_t>(data + 56);

    if (out.gamePacketType == proto::kGamePacketCallFunction && size >= 61)
    {
        out.isCallFunction = true;
        ParseVariantList(data + 60, size - 60, out.variants, 64);
        if (!out.variants.empty()) out.functionName = out.variants[0].GetString();
    }
    return true;
}

std::vector<std::uint8_t> BuildTextPacket(int msgType, const std::string& text)
{
    std::vector<std::uint8_t> out(4 + text.size() + 1, 0);
    WriteLE<std::int32_t>(out.data(), static_cast<std::int32_t>(msgType));
    if (!text.empty()) std::memcpy(out.data() + 4, text.data(), text.size());
    out.back() = 0;
    return out;
}

std::vector<std::uint8_t> BuildStatePacket(std::int32_t netId, std::int32_t characterState, float x, float y, float xSpeed, float ySpeed, std::int32_t punchX, std::int32_t punchY)
{
    std::vector<std::uint8_t> out(60, 0);
    WriteLE<std::int32_t>(out.data(), 4);
    WriteLE<std::int32_t>(out.data() + 4, proto::kGamePacketState);
    WriteLE<std::int32_t>(out.data() + 8, netId);
    WriteLE<std::int32_t>(out.data() + 16, characterState);
    WriteLE<float>(out.data() + 28, x);
    WriteLE<float>(out.data() + 32, y);
    WriteLE<float>(out.data() + 36, xSpeed);
    WriteLE<float>(out.data() + 40, ySpeed);
    WriteLE<std::int32_t>(out.data() + 48, punchX);
    WriteLE<std::int32_t>(out.data() + 52, punchY);
    return out;
}

std::vector<std::uint8_t> BuildPingPacket(std::uint32_t nonce, std::int32_t netId)
{
    std::vector<std::uint8_t> out(60, 0);
    WriteLE<std::int32_t>(out.data(), 4);
    WriteLE<std::int32_t>(out.data() + 4, proto::kGamePacketPingReply);
    WriteLE<std::int32_t>(out.data() + 8, netId);
    WriteLE<std::uint32_t>(out.data() + 24, nonce);
    return out;
}

std::string BuildEnterGameText()
{
    return "action|enter_game\ninvitedWorld|\ncrossplaySetting|0\n";
}

std::string BuildJoinRequestText(const std::string& worldName)
{
    return "action|join_request\nname|" + worldName + "\ninvitedWorld|0\n";
}

std::string BuildChatText(const std::string& message)
{
    return "action|input\n|text|" + message;
}

std::string BuildWorldButtonText(const std::string& button)
{
    return "action|world_button\n|" + button + "\n";
}

std::string FindTextField(const std::string& text, const std::string& key)
{
    for (const auto& line : SplitLines(text))
    {
        if (line.empty()) continue;
        auto parts = Split(line, '|');
        if (parts.empty()) continue;
        if (parts[0] == key)
        {
            if (parts.size() >= 2) return parts[1];
            return "";
        }
    }
    return "";
}

bool TextContainsLine(const std::string& text, const std::string& needle)
{
    return text.find(needle) != std::string::npos;
}

std::string NormalizeStrippedText(const std::string& text)
{
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        unsigned char c = static_cast<unsigned char>(text[i]);
        if (c == '`' && i + 1 < text.size())
        {
            ++i;
            continue;
        }
        out.push_back(static_cast<char>(c));
    }
    return out;
}
}
