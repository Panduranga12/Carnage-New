#pragma once

#include "Types.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace Carnage {

// Exact C++ port of RLGC::DefaultObsPadded(2) (127 floats).
class DefaultObsPadded {
public:
    static constexpr int MAX_PLAYERS = 2;
    static constexpr int PLAYER_OBS_SIZE = 19;
    static constexpr int OBS_SIZE = 127;

    static void BuildObs(const PlayerState& localPlayer, const GameState& state, std::array<float, OBS_SIZE>& out) {
        constexpr Vec posCoef{ 1.f / 4096.f, 1.f / 5120.f, 1.f / 2044.f };
        constexpr float velCoef = 1.f / 2300.f;
        constexpr float angVelCoef = 1.f / 5.5f;

        const bool inv = (localPlayer.team == 1);
        const PhysState ball = InvertPhys(state.ball, inv);
        const auto& pads = inv ? state.boostPadsInv : state.boostPads;

        float* dst = out.data();
        auto writeVec = [&](const Vec& v) {
            *dst++ = v.x;
            *dst++ = v.y;
            *dst++ = v.z;
        };

        writeVec(ball.pos * posCoef);
        writeVec(ball.vel * velCoef);
        writeVec(ball.angVel * angVelCoef);

        for (int i = 0; i < 8; i++)
            *dst++ = localPlayer.prevAction[i];

        for (int i = 0; i < BOOST_LOCATIONS_AMOUNT; i++)
            *dst++ = static_cast<float>(pads[i]);

        auto writePlayer = [&](const PlayerState& p) {
            const PhysState phys = InvertPhys(p, inv);
            writeVec(phys.pos * posCoef);
            writeVec(phys.rotMat.forward);
            writeVec(phys.rotMat.up);
            writeVec(phys.vel * velCoef);
            writeVec(phys.angVel * angVelCoef);
            *dst++ = p.boost / 100.f;
            *dst++ = p.isOnGround ? 1.f : 0.f;
            *dst++ = p.hasFlipOrJump ? 1.f : 0.f;
            *dst++ = p.isDemoed ? 1.f : 0.f;
        };

        writePlayer(localPlayer);

        constexpr int tmTarget = MAX_PLAYERS - 1;
        constexpr int oppTarget = MAX_PLAYERS;
        int tmWritten = 0;
        int oppWritten = 0;

        float* tmDst = dst;
        float* oppDst = dst + tmTarget * PLAYER_OBS_SIZE;
        std::memset(dst, 0, static_cast<size_t>(tmTarget + oppTarget) * PLAYER_OBS_SIZE * sizeof(float));

        for (const PlayerState& other : state.players) {
            if (other.carId == localPlayer.carId)
                continue;
            if (other.team == localPlayer.team) {
                if (tmWritten < tmTarget) {
                    dst = tmDst + tmWritten * PLAYER_OBS_SIZE;
                    writePlayer(other);
                    tmWritten++;
                }
            } else {
                if (oppWritten < oppTarget) {
                    dst = oppDst + oppWritten * PLAYER_OBS_SIZE;
                    writePlayer(other);
                    oppWritten++;
                }
            }
        }
    }
};

} // namespace Carnage
