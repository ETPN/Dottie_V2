#include "ImuFilter.h"

#include <cmath>

namespace {

struct Vec3 {
    float x;
    float y;
    float z;
};

float dot3(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

Vec3 cross3(Vec3 a, Vec3 b) {
    return {
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x,
    };
}

float norm3(Vec3 v) {
    return std::sqrt(dot3(v, v));
}

Vec3 normalize3(Vec3 v) {
    const float n = norm3(v);
    if (n <= 1e-6f) {
        return {0.0f, 0.0f, 0.0f};
    }
    const float inv = 1.0f / n;
    return {v.x * inv, v.y * inv, v.z * inv};
}

}  // namespace

ImuFilter::ImuFilter() {
    setCalibration(0.0f, 0.0f, 1.0f);
}

void ImuFilter::setCalibration(float baseX, float baseY, float baseZ) {
    Vec3 base{baseX, baseY, baseZ};
    if (!std::isfinite(base.x) || !std::isfinite(base.y) || !std::isfinite(base.z) ||
        norm3(base) < 0.05f) {
        base = {0.0f, 0.0f, 1.0f};
    }

    baseX_ = base.x;
    baseY_ = base.y;
    baseZ_ = base.z;

    const Vec3 up = normalize3(base);

    // Project sensor axis onto the plane perpendicular to resting gravity
    Vec3 fwd{};
    Vec3 lat{};
    if (std::fabs(up.y) > std::fabs(up.z) && std::fabs(up.y) > std::fabs(up.x)) {
        // Upright dash mount: project sensor +Z onto horizontal plane as forward
        const Vec3 zAxis{0.0f, 0.0f, 1.0f};
        const float zDotUp = dot3(zAxis, up);
        Vec3 projZ{
            zAxis.x - zDotUp * up.x,
            zAxis.y - zDotUp * up.y,
            zAxis.z - zDotUp * up.z,
        };
        if (norm3(projZ) >= 1e-4f) {
            fwd = normalize3(projZ);
            lat = normalize3(cross3(up, fwd));
        } else {
            const Vec3 xAxis{1.0f, 0.0f, 0.0f};
            const float xDotUp = dot3(xAxis, up);
            Vec3 projX{
                xAxis.x - xDotUp * up.x,
                xAxis.y - xDotUp * up.y,
                xAxis.z - xDotUp * up.z,
            };
            lat = normalize3(projX);
            fwd = normalize3(cross3(lat, up));
        }
    } else {
        const Vec3 xAxis{1.0f, 0.0f, 0.0f};
        const float xDotUp = dot3(xAxis, up);
        Vec3 projX{
            xAxis.x - xDotUp * up.x,
            xAxis.y - xDotUp * up.y,
            xAxis.z - xDotUp * up.z,
        };

        if (norm3(projX) >= 1e-4f) {
            fwd = normalize3(projX);
            lat = normalize3(cross3(up, fwd));
        } else {
            // Sensor +X is nearly vertical: project +Y to define lateral, then fwd = lat x up
            const Vec3 yAxis{0.0f, 1.0f, 0.0f};
            const float yDotUp = dot3(yAxis, up);
            Vec3 projY{
                yAxis.x - yDotUp * up.x,
                yAxis.y - yDotUp * up.y,
                yAxis.z - yDotUp * up.z,
            };
            lat = normalize3(projY);
            fwd = normalize3(cross3(lat, up));
        }
    }

    fwdX_ = fwd.x;
    fwdY_ = fwd.y;
    fwdZ_ = fwd.z;

    latX_ = lat.x;
    latY_ = lat.y;
    latZ_ = lat.z;

    upX_ = up.x;
    upY_ = up.y;
    upZ_ = up.z;

    filteredLon_ = 0.0f;
    filteredLat_ = 0.0f;
    filteredVert_ = 0.0f;
}

void ImuFilter::calibrate(float rawX, float rawY, float rawZ) {
    setCalibration(rawX, rawY, rawZ);
}

ImuReading ImuFilter::update(float rawX,
                             float rawY,
                             float rawZ,
                             bool flipLon,
                             bool flipLat,
                             float alpha) {
    if (!std::isfinite(rawX) || !std::isfinite(rawY) || !std::isfinite(rawZ)) {
        return {filteredLon_, filteredLat_, filteredVert_};
    }

    if (!std::isfinite(alpha)) {
        alpha = 0.35f;
    } else if (alpha < 0.0f) {
        alpha = 0.0f;
    } else if (alpha > 1.0f) {
        alpha = 1.0f;
    }

    const Vec3 delta{rawX - baseX_, rawY - baseY_, rawZ - baseZ_};

    float lon = dot3(delta, {fwdX_, fwdY_, fwdZ_});
    float lat = dot3(delta, {latX_, latY_, latZ_});
    const float vert = dot3(delta, {upX_, upY_, upZ_});

    if (flipLon) {
        lon = -lon;
    }
    if (flipLat) {
        lat = -lat;
    }

    filteredLon_ += alpha * (lon - filteredLon_);
    filteredLat_ += alpha * (lat - filteredLat_);
    filteredVert_ += alpha * (vert - filteredVert_);

    return {filteredLon_, filteredLat_, filteredVert_};
}
