#pragma once

#include "Types.h"

#include <cstdint>
#include <vector>

namespace Carnage {

// Exact C++ port of RLGC::DefaultAction + RLGC::CarnageAction (108 discrete actions).
class CarnageAction {
public:
    static constexpr int NUM_ACTIONS = 108;

    CarnageAction() {
        constexpr float rB[2] = { 0.f, 1.f };
        constexpr float rF[3] = { -1.f, 0.f, 1.f };

        // Ground actions (24)
        for (float throttle : rF) {
            for (float steer : rF) {
                for (float boost : rB) {
                    for (float handbrake : rB) {
                        if (boost == 1.f && throttle != 1.f)
                            continue;
                        actions_.push_back({ throttle, steer, 0.f, steer, 0.f, 0.f, boost, handbrake });
                    }
                }
            }
        }

        const int numGroundActions = static_cast<int>(actions_.size());

        // Aerial actions (66)
        for (float pitch : rF) {
            for (float yaw : rF) {
                for (float roll : rF) {
                    for (float jump : rB) {
                        for (float boost : rB) {
                            if (jump == 1.f && yaw != 0.f)
                                continue;
                            if (pitch == 0.f && roll == 0.f && jump == 0.f)
                                continue;
                            const float handbrake =
                                (jump == 1.f && (pitch != 0.f || yaw != 0.f || roll != 0.f)) ? 1.f : 0.f;
                            actions_.push_back({ boost, yaw, pitch, yaw, roll, jump, boost, handbrake });
                        }
                    }
                }
            }
        }

        const int nBase = static_cast<int>(actions_.size());
        groundMask_.assign(nBase, 0);
        airMask_.assign(nBase, 0);
        jumpMask_.assign(nBase, 0);
        boostMask_.assign(nBase, 0);

        for (int i = 0; i < nBase; i++) {
            const Action& a = actions_[i];
            if (a.jump != 0.f)
                jumpMask_[i] = 1;
            if (a.boost != 0.f)
                boostMask_[i] = 1;
            if (i < numGroundActions)
                groundMask_[i] = 1;
            if (i > numGroundActions && a.jump == 0.f)
                airMask_[i] = 1;
            if (i < numGroundActions) {
                if (a.throttle == a.boost && (a.yaw != 0.f) == (a.handbrake != 0.f))
                    airMask_[i] = 1;
            }
        }

        // CarnageAction: repeat jump-bearing rows while preserving legality masks.
        for (int i = 0; i < nBase; i++) {
            if (actions_[i].jump == 0.f)
                continue;
            actions_.push_back(actions_[i]);
            groundMask_.push_back(groundMask_[i]);
            airMask_.push_back(airMask_[i]);
            jumpMask_.push_back(jumpMask_[i]);
            boostMask_.push_back(boostMask_[i]);
        }
    }

    int NumActions() const { return static_cast<int>(actions_.size()); }

    void FillActionMask(const PlayerState& player, uint8_t* outMask) const {
        const int n = static_cast<int>(actions_.size());
        const auto& base = player.isOnGround ? groundMask_ : airMask_;
        const bool canJump = player.hasFlipOrJump || player.isTurtled;
        const bool hasBoost = player.boost > 0.f;

        for (int i = 0; i < n; i++) {
            uint8_t m = base[i];
            if (!hasBoost && boostMask_[i])
                m = 0;
            if (canJump && jumpMask_[i])
                m = 1;
            outMask[i] = m;
        }
    }

    const Action& ParseAction(int index) const { return actions_[index]; }

private:
    std::vector<Action> actions_;
    std::vector<uint8_t> groundMask_;
    std::vector<uint8_t> airMask_;
    std::vector<uint8_t> jumpMask_;
    std::vector<uint8_t> boostMask_;
};

} // namespace Carnage
