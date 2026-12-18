#include "RLBotClient.h"

#include <cmath>
#include <cstdio>

namespace Carnage {
namespace {

Vec ToVec(const rlbot::flat::Vector3& v) {
    return { v.x(), v.y(), v.z() };
}

PhysState ToPhysState(const rlbot::flat::Physics* phys) {
    PhysState obj{};
    if (!phys) return obj;
    obj.pos = ToVec(phys->location());
    obj.rotMat = RotatorToForwardUp(
        phys->rotation().pitch(),
        phys->rotation().yaw(),
        phys->rotation().roll()
    );
    obj.vel = ToVec(phys->velocity());
    obj.angVel = ToVec(phys->angular_velocity());
    return obj;
}

bool HasFlipOrJump(const rlbot::flat::PlayerInfo* p) {
    const auto air = p->air_state();
    if (air == rlbot::flat::AirState::OnGround)
        return true;
    if (air == rlbot::flat::AirState::InAir
        && !p->has_jumped()
        && !p->has_double_jumped()
        && !p->has_dodged()) {
        return true;
    }
    return p->dodge_timeout() > 0.f && !p->has_double_jumped() && !p->has_dodged();
}

PlayerState ToPlayerState(const rlbot::flat::PlayerInfo* info, uint32_t carId) {
    PlayerState ps{};
    static_cast<PhysState&>(ps) = ToPhysState(info->physics());
    ps.carId = carId;
    ps.team = static_cast<int>(info->team());
    ps.boost = static_cast<float>(info->boost());
    ps.isOnGround = (info->air_state() == rlbot::flat::AirState::OnGround);
    ps.hasFlipOrJump = HasFlipOrJump(info);
    ps.isTurtled = !ps.isOnGround
        && ps.rotMat.up.z < -0.85f
        && ps.pos.z < 60.f
        && std::abs(ps.vel.z) < 50.f;
    ps.isDemoed = (info->demolished_timeout() >= 0.f);
    return ps;
}

} // namespace

CarnageBot::CarnageBot(
    std::unordered_set<unsigned> indices_,
    unsigned team_,
    std::string name_,
    std::shared_ptr<SharedBotContext> ctx
) noexcept
    : rlbot::Bot(std::move(indices_), team_, std::move(name_))
    , ctx_(std::move(ctx))
{
    for (unsigned idx : indices) {
        std::printf("Team %u Index %u: %s initialized\n", team, idx, name.c_str());
    }
}

void CarnageBot::initialize(
    rlbot::flat::ControllableTeamInfo const* /*controllableTeamInfo*/,
    rlbot::flat::FieldInfo const* fieldInfo,
    rlbot::flat::MatchConfiguration const* /*matchConfiguration*/
) noexcept {
    hasPadMap_ = false;
    const auto* pads = fieldInfo ? fieldInfo->boost_pads() : nullptr;
    if (!pads || pads->size() != BOOST_LOCATIONS_AMOUNT) {
        for (int i = 0; i < BOOST_LOCATIONS_AMOUNT; i++)
            padIndexMap_[i] = i;
        return;
    }

    std::array<bool, BOOST_LOCATIONS_AMOUNT> used{};
    for (int i = 0; i < BOOST_LOCATIONS_AMOUNT; i++) {
        int bestIdx = -1;
        float bestDistSq = 1e30f;
        for (int j = 0; j < static_cast<int>(pads->size()); j++) {
            if (used[j]) continue;
            const auto* loc = pads->Get(j)->location();
            if (!loc) continue;
            const float dx = loc->x() - BOOST_LOCATIONS[i].x;
            const float dy = loc->y() - BOOST_LOCATIONS[i].y;
            const float distSq = dx * dx + dy * dy;
            if (distSq < bestDistSq) {
                bestDistSq = distSq;
                bestIdx = j;
            }
        }
        if (bestIdx < 0) {
            for (int k = 0; k < BOOST_LOCATIONS_AMOUNT; k++)
                padIndexMap_[k] = k;
            return;
        }
        used[bestIdx] = true;
        padIndexMap_[i] = bestIdx;
    }
    hasPadMap_ = true;
}

void CarnageBot::update(
    rlbot::flat::GamePacket const* packet,
    rlbot::flat::BallPrediction const* /*ballPrediction*/
) noexcept {
    if (!packet || !packet->match_info() || !packet->balls() || packet->balls()->size() == 0)
        return;

    const auto* players = packet->players();
    if (!players || players->size() == 0)
        return;

    const unsigned curFrame = packet->match_info()->frame_num();
    int ticksElapsed = prevFrameInit_ ? static_cast<int>(curFrame - prevFrame_) : 1;
    prevFrame_ = curFrame;
    prevFrameInit_ = true;
    if (ticksElapsed < 1 || ticksElapsed > TICK_SKIP)
        ticksElapsed = 1;

    if (ticks_ >= 0)
        ticks_ += ticksElapsed;

    GameState gs{};
    gs.ball = ToPhysState(packet->balls()->Get(0)->physics());

    const int numPlayers = static_cast<int>(players->size());
    gs.players.reserve(numPlayers);
    for (int i = 0; i < numPlayers; i++) {
        gs.players.push_back(ToPlayerState(players->Get(i), static_cast<uint32_t>(i) + 1));
    }

    const auto* pktPads = packet->boost_pads();
    if (pktPads) {
        const int pktPadCount = static_cast<int>(pktPads->size());
        for (int i = 0; i < BOOST_LOCATIONS_AMOUNT; i++) {
            const int mappedIdx = hasPadMap_ ? padIndexMap_[i] : i;
            const uint8_t active = (mappedIdx >= 0 && mappedIdx < pktPadCount && pktPads->Get(mappedIdx)->is_active()) ? 1 : 0;
            gs.boostPads[i] = active;
            gs.boostPadsInv[BOOST_LOCATIONS_AMOUNT - i - 1] = active;
        }
    }

    for (unsigned index : indices) {
        if (index >= gs.players.size())
            continue;

        CarControlState& st = carStates_[index];
        PlayerState& localPlayer = gs.players[index];
        localPlayer.prevAction = st.current;

        if (updateAction_) {
            std::lock_guard<std::mutex> lock(ctx_->inferMutex);
            st.queued = ctx_->policy->InferAction(localPlayer, gs);
        }

        if (ticks_ >= (ACTION_DELAY - 1) || ticks_ == -1) {
            st.current = st.queued;
        }

        const Action& c = st.current;
        setOutput(index, {
            c.throttle,
            c.steer,
            c.pitch,
            c.yaw,
            c.roll,
            c.jump > 0.f,
            c.boost > 0.f,
            c.handbrake > 0.f,
            false,
        });
    }

    if (updateAction_)
        updateAction_ = false;

    if (ticks_ >= TICK_SKIP || ticks_ == -1) {
        ticks_ = 0;
        updateAction_ = true;
    }
}

} // namespace Carnage
