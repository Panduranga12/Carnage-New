#pragma once

#include "CarnagePolicy.h"
#include "Types.h"

#include <rlbot/Bot.h>

#include <array>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace Carnage {

struct SharedBotContext {
    std::shared_ptr<CarnagePolicy> policy;
    std::mutex inferMutex;
};

class CarnageBot final : public rlbot::Bot {
public:
    static constexpr int TICK_SKIP = 8;
    static constexpr int ACTION_DELAY = 7;

    CarnageBot(
        std::unordered_set<unsigned> indices,
        unsigned team,
        std::string name,
        std::shared_ptr<SharedBotContext> ctx
    ) noexcept;

    ~CarnageBot() noexcept override = default;

    void initialize(
        rlbot::flat::ControllableTeamInfo const* controllableTeamInfo,
        rlbot::flat::FieldInfo const* fieldInfo,
        rlbot::flat::MatchConfiguration const* matchConfiguration
    ) noexcept override;

    void update(
        rlbot::flat::GamePacket const* packet,
        rlbot::flat::BallPrediction const* ballPrediction
    ) noexcept override;

private:
    struct CarControlState {
        Action queued{};
        Action current{};
    };

    std::shared_ptr<SharedBotContext> ctx_;
    std::array<int, BOOST_LOCATIONS_AMOUNT> padIndexMap_{};
    bool hasPadMap_ = false;

    std::unordered_map<unsigned, CarControlState> carStates_;
    unsigned prevFrame_ = 0;
    bool prevFrameInit_ = false;
    int ticks_ = -1;
    bool updateAction_ = true;
};

} // namespace Carnage
