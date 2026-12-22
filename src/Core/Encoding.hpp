#pragma once

#include <cstdint>
#include <string>

namespace mb
{
std::string Base64Encode(const std::uint8_t* data, std::size_t size);
std::string Base64Encode(const std::string& data);
std::string Base64Decode(const std::string& input);
std::string UrlEncodeComponent(const std::string& input);
}
