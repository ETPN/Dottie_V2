#pragma once

#include "ConfigModel.h"

class ConfigStore {
public:
    bool load(DottieConfig& cfg);
    bool save(const DottieConfig& cfg);
    void resetDefaults(DottieConfig& cfg);
};
