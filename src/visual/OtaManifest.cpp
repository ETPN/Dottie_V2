#include "OtaManifest.h"

#include <cctype>
#include <cstddef>
#include <cstring>

namespace OtaManifest {

namespace {

void parseParts(const char* s, uint32_t out[3]) {
    out[0] = 0;
    out[1] = 0;
    out[2] = 0;
    if (s == nullptr) {
        return;
    }
    if (s[0] == 'v' || s[0] == 'V') {
        ++s;
    }
    size_t idx = 0;
    uint32_t acc = 0;
    bool inNum = false;
    while (*s != '\0' && idx < 3u) {
        const unsigned char ch = static_cast<unsigned char>(*s);
        if (ch >= '0' && ch <= '9') {
            acc = acc * 10u + static_cast<uint32_t>(ch - '0');
            inNum = true;
        } else if (ch == '.') {
            out[idx++] = acc;
            acc = 0;
            inNum = false;
        } else {
            break;
        }
        ++s;
    }
    if (inNum && idx < 3u) {
        out[idx] = acc;
    }
}

}  // namespace

int compareSemver(const char* a, const char* b) {
    uint32_t pa[3]{};
    uint32_t pb[3]{};
    parseParts(a, pa);
    parseParts(b, pb);
    for (size_t i = 0; i < 3u; ++i) {
        if (pa[i] < pb[i]) return -1;
        if (pa[i] > pb[i]) return 1;
    }
    return 0;
}

bool isSafeHttpUrl(const char* url) {
    if (url == nullptr) {
        return false;
    }
    const size_t len = std::strlen(url);
    if (len < 10u || len > 240u) {
        return false;
    }
    const bool hasHttp = (std::strncmp(url, "http://", 7) == 0);
    const bool hasHttps = (std::strncmp(url, "https://", 8) == 0);
    if (!hasHttp && !hasHttps) {
        return false;
    }
    for (size_t i = 0; i < len; ++i) {
        const unsigned char ch = static_cast<unsigned char>(url[i]);
        if (ch <= 0x20u || ch == 0x7Fu) {
            return false;
        }
    }
    return true;
}

bool isSafeHttpsUrl(const char* url) {
    if (!isSafeHttpUrl(url)) {
        return false;
    }
    return std::strlen(url) >= 11u && std::strncmp(url, "https://", 8) == 0;
}

bool isValidMd5Hex(const char* md5) {
    if (md5 == nullptr || std::strlen(md5) != 32u) {
        return false;
    }
    for (size_t i = 0; i < 32u; ++i) {
        const unsigned char ch = static_cast<unsigned char>(md5[i]);
        const bool isHex = (ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F');
        if (!isHex) {
            return false;
        }
    }
    return true;
}

bool isValidEspImageHeader(const uint8_t* header, size_t len, uint16_t expectedChipId) {
    if (header == nullptr || len < 14u) {
        return false;
    }
    if (header[0] != 0xE9u) {
        return false;
    }
    const uint16_t chipId = static_cast<uint16_t>(header[12]) | (static_cast<uint16_t>(header[13]) << 8);
    return chipId == expectedChipId;
}

}  // namespace OtaManifest
