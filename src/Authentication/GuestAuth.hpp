#pragma once

#include "../Core/Config.hpp"
#include "../Core/Common.hpp"

#include <string>

namespace mb
{
struct GuestIdentity
{
    std::uint32_t botId = 1;
    std::string guestBase;
    std::string mac;
    std::string rid;
    std::string displayPlaceholder;
};

GuestIdentity MakeGuestIdentity(std::uint32_t botId, std::uint32_t namespaceTag = 0);
std::string BuildGuestTokenPayload(const GuestIdentity& identity, const AuthConfig& auth);
std::string BuildMasterLoginText(const GuestIdentity& identity, const AuthConfig& auth);
std::string BuildGameLoginText(const GuestIdentity& identity, const AuthConfig& auth, std::uint32_t token, std::uint32_t uid, std::uint32_t logonMode);
std::string BuildGameRedirectLoginText(const GuestIdentity& identity, const AuthConfig& auth, std::uint32_t token, std::uint32_t uid, std::uint32_t logonMode, const std::string& doorId);
}
