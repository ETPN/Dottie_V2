#pragma once

namespace AppVersion {

constexpr const char* kFirmwareVersion = "2.0.0";

#ifdef DOTTIE_BOARD_S3_185
constexpr const char* kBoardTarget = "esp32s3_185";
#else
constexpr const char* kBoardTarget = "esp32dev";
#endif

constexpr const char* kDefaultOtaManifestUrl =
    "https://github.com/ETPN/Dottie_V2/releases/latest/download/manifest.json";
constexpr const char* kDefaultPacksIndexUrl =
    "https://raw.githubusercontent.com/ETPN/Dottie/main/packs/index.json";
constexpr const char* kDefaultPacksBaseUrl =
    "https://raw.githubusercontent.com/ETPN/Dottie/main/packs/";

}  // namespace AppVersion
