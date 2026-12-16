#pragma once

#include <cstddef>
#include <cstdint>

namespace OtaManifest {

int compareSemver(const char* a, const char* b);
bool isSafeHttpUrl(const char* url);
bool isSafeHttpsUrl(const char* url);
bool isValidMd5Hex(const char* md5);
bool isValidEspImageHeader(const uint8_t* header, size_t len, uint16_t expectedChipId);

}  // namespace OtaManifest
