#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace Carnage {

struct Vec {
    float x = 0.f;
    float y = 0.f;
    float z = 0.f;

    constexpr Vec() = default;
    constexpr Vec(float x_, float y_, float z_) : x(x_), y(y_), z(z_) {}

    constexpr Vec operator+(const Vec& o) const { return { x + o.x, y + o.y, z + o.z }; }
    constexpr Vec operator-(const Vec& o) const { return { x - o.x, y - o.y, z - o.z }; }
    constexpr Vec operator*(float s) const { return { x * s, y * s, z * s }; }
    constexpr Vec operator*(const Vec& o) const { return { x * o.x, y * o.y, z * o.z }; }
};

struct RotMat {
    Vec forward{ 1.f, 0.f, 0.f };
    Vec up{ 0.f, 0.f, 1.f };
};

// Exact port of RocketSim Angle::ToRotMat() -> btMatrix3x3::setEulerYPR(yaw, -pitch, -roll)
inline RotMat RotatorToForwardUp(float pitch, float yaw, float roll) {
    const float ex = -roll;
    const float ey = -pitch;
    const float ez = yaw;

    const float ci = std::cos(ex);
    const float si = std::sin(ex);
    const float cj = std::cos(ey);
    const float sj = std::sin(ey);
    const float ch = std::cos(ez);
    const float sh = std::sin(ez);

    const float cc = ci * ch;
    const float cs = ci * sh;
    const float sc = si * ch;
    const float ss = si * sh;

    RotMat mat;
    mat.forward = { cj * ch, cj * sh, -sj };
    mat.up = { sj * cc + ss, sj * cs - sc, cj * ci };
    return mat;
}

struct PhysState {
    Vec pos;
    RotMat rotMat;
    Vec vel;
    Vec angVel;
};

inline PhysState InvertPhys(const PhysState& p, bool inv) {
    if (!inv) return p;
    PhysState out = p;
    out.pos = { -p.pos.x, -p.pos.y, p.pos.z };
    out.vel = { -p.vel.x, -p.vel.y, p.vel.z };
    out.angVel = { -p.angVel.x, -p.angVel.y, p.angVel.z };
    out.rotMat.forward = { -p.rotMat.forward.x, -p.rotMat.forward.y, p.rotMat.forward.z };
    out.rotMat.up = { -p.rotMat.up.x, -p.rotMat.up.y, p.rotMat.up.z };
    return out;
}

struct Action {
    float throttle = 0.f;
    float steer = 0.f;
    float pitch = 0.f;
    float yaw = 0.f;
    float roll = 0.f;
    float jump = 0.f;
    float boost = 0.f;
    float handbrake = 0.f;

    float operator[](int idx) const {
        switch (idx) {
            case 0: return throttle;
            case 1: return steer;
            case 2: return pitch;
            case 3: return yaw;
            case 4: return roll;
            case 5: return jump;
            case 6: return boost;
            case 7: return handbrake;
            default: return 0.f;
        }
    }
};

struct PlayerState : PhysState {
    uint32_t carId = 0;
    int team = 0;
    float boost = 0.f;
    bool isOnGround = false;
    bool hasFlipOrJump = false;
    bool isTurtled = false;
    bool isDemoed = false;
    Action prevAction{};
};

constexpr int BOOST_LOCATIONS_AMOUNT = 34;

constexpr std::array<Vec, BOOST_LOCATIONS_AMOUNT> BOOST_LOCATIONS = {{
    { 0.f, -4240.f, 70.f },
    { -1792.f, -4184.f, 70.f },
    { 1792.f, -4184.f, 70.f },
    { -3072.f, -4096.f, 73.f },
    { 3072.f, -4096.f, 73.f },
    { -940.f, -3308.f, 70.f },
    { 940.f, -3308.f, 70.f },
    { 0.f, -2816.f, 70.f },
    { -3584.f, -2484.f, 70.f },
    { 3584.f, -2484.f, 70.f },
    { -1788.f, -2300.f, 70.f },
    { 1788.f, -2300.f, 70.f },
    { -2048.f, -1036.f, 70.f },
    { 0.f, -1024.f, 70.f },
    { 2048.f, -1036.f, 70.f },
    { -3584.f, 0.f, 73.f },
    { -1024.f, 0.f, 70.f },
    { 1024.f, 0.f, 70.f },
    { 3584.f, 0.f, 73.f },
    { -2048.f, 1036.f, 70.f },
    { 0.f, 1024.f, 70.f },
    { 2048.f, 1036.f, 70.f },
    { -1788.f, 2300.f, 70.f },
    { 1788.f, 2300.f, 70.f },
    { -3584.f, 2484.f, 70.f },
    { 3584.f, 2484.f, 70.f },
    { 0.f, 2816.f, 70.f },
    { -940.f, 3310.f, 70.f },
    { 940.f, 3308.f, 70.f },
    { -3072.f, 4096.f, 73.f },
    { 3072.f, 4096.f, 73.f },
    { -1792.f, 4184.f, 70.f },
    { 1792.f, 4184.f, 70.f },
    { 0.f, 4240.f, 70.f }
}};

struct GameState {
    PhysState ball;
    std::vector<PlayerState> players;
    std::array<uint8_t, BOOST_LOCATIONS_AMOUNT> boostPads{};
    std::array<uint8_t, BOOST_LOCATIONS_AMOUNT> boostPadsInv{};
};

} // namespace Carnage
