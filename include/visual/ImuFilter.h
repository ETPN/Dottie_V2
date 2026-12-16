#pragma once

struct ImuReading {
    float lonG;
    float latG;
    float vertG;
};

class ImuFilter {
public:
    ImuFilter();

    void setCalibration(float baseX, float baseY, float baseZ);
    void calibrate(float rawX, float rawY, float rawZ);
    ImuReading update(float rawX,
                      float rawY,
                      float rawZ,
                      bool flipLon,
                      bool flipLat,
                      float alpha = 0.35f);

    float baseX() const { return baseX_; }
    float baseY() const { return baseY_; }
    float baseZ() const { return baseZ_; }

private:
    float baseX_ = 0.0f;
    float baseY_ = 0.0f;
    float baseZ_ = 1.0f;

    float fwdX_ = 1.0f;
    float fwdY_ = 0.0f;
    float fwdZ_ = 0.0f;

    float latX_ = 0.0f;
    float latY_ = 1.0f;
    float latZ_ = 0.0f;

    float upX_ = 0.0f;
    float upY_ = 0.0f;
    float upZ_ = 1.0f;

    float filteredLon_ = 0.0f;
    float filteredLat_ = 0.0f;
    float filteredVert_ = 0.0f;
};
