#pragma once

#include "CarnageAction.h"
#include "DefaultObsPadded.h"
#include "Types.h"

#include <torch/torch.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace Carnage {

class CarnagePolicy {
public:
    CarnagePolicy() {
        constexpr int64_t hiddenSizes[3] = { 2048, 2048, 1024 };
        int64_t lastSize = DefaultObsPadded::OBS_SIZE;

        seq_ = torch::nn::Sequential();
        for (int64_t size : hiddenSizes) {
            seq_->push_back(torch::nn::Linear(lastSize, size));
            seq_->push_back(torch::nn::LayerNorm(torch::nn::LayerNormOptions({ size })));
            seq_->push_back(torch::nn::ReLU());
            lastSize = size;
        }
        seq_->push_back(torch::nn::Linear(lastSize, CarnageAction::NUM_ACTIONS));
        seq_->to(torch::kCPU);
        seq_->eval();
    }

    void Load(const std::filesystem::path& policyPath) {
        if (!std::filesystem::exists(policyPath)) {
            throw std::runtime_error("Model file not found: " + policyPath.string());
        }

        std::ifstream in(policyPath, std::ios::binary);
        if (!in.good()) {
            throw std::runtime_error("Failed to open model file: " + policyPath.string());
        }

        const auto sizesBefore = ParamNumels();
        torch::load(seq_, in, torch::kCPU);
        const auto sizesAfter = ParamNumels();

        if (sizesBefore != sizesAfter) {
            throw std::runtime_error("Loaded POLICY.lt parameter layout does not match Carnage-New network.");
        }
        seq_->eval();
    }

    Action InferAction(const PlayerState& localPlayer, const GameState& state) {
        std::array<float, DefaultObsPadded::OBS_SIZE> obs{};
        DefaultObsPadded::BuildObs(localPlayer, state, obs);

        std::array<uint8_t, CarnageAction::NUM_ACTIONS> mask{};
        actionParser_.FillActionMask(localPlayer, mask.data());

        torch::NoGradGuard noGrad;
        auto x = torch::from_blob(
            obs.data(),
            { 1, DefaultObsPadded::OBS_SIZE },
            torch::TensorOptions().dtype(torch::kFloat32)
        );
        auto m = torch::from_blob(
            mask.data(),
            { 1, CarnageAction::NUM_ACTIONS },
            torch::TensorOptions().dtype(torch::kUInt8)
        ).to(torch::kBool);

        auto logits = seq_->forward(x);
        logits = logits.masked_fill(m.logical_not(), -1e10f);
        const int actionIdx = static_cast<int>(logits.argmax(-1).item<int64_t>());
        return actionParser_.ParseAction(actionIdx);
    }

private:
    std::vector<int64_t> ParamNumels() const {
        std::vector<int64_t> numels;
        for (const auto& p : seq_->parameters(true)) {
            numels.push_back(p.numel());
        }
        return numels;
    }

    torch::nn::Sequential seq_{ nullptr };
    CarnageAction actionParser_;
};

} // namespace Carnage
