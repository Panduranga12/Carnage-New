#include "RLBotClient.h"

#include <rlbot/BotManager.h>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <string>

namespace {

inline void Trim(std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r' || s[start] == '\n'))
        ++start;
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n'))
        --end;
    s = s.substr(start, end - start);
}

std::optional<std::string> ReadAgentIdFromBotToml(const std::filesystem::path& path) {
    std::ifstream f(path);
    if (!f.is_open()) return std::nullopt;

    bool inSettings = false;
    std::string line;
    while (std::getline(f, line)) {
        if (auto hash = line.find('#'); hash != std::string::npos)
            line.erase(hash);
        Trim(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            inSettings = (line == "[settings]");
            continue;
        }
        if (!inSettings) continue;

        if (line.rfind("agent_id", 0) == 0) {
            const auto eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string rhs = line.substr(eq + 1);
            Trim(rhs);
            if (rhs.size() < 2) continue;
            const char q = rhs.front();
            if (q != '"' && q != '\'') continue;
            const auto endq = rhs.find(q, 1);
            if (endq == std::string::npos) continue;
            return rhs.substr(1, endq - 1);
        }
    }
    return std::nullopt;
}

std::shared_ptr<Carnage::SharedBotContext>& SpawnContext() noexcept {
    static std::shared_ptr<Carnage::SharedBotContext> ctx;
    return ctx;
}

std::unique_ptr<rlbot::Bot> SpawnBot(
    std::unordered_set<unsigned> indices,
    unsigned team,
    std::string name
) noexcept {
    auto ctx = SpawnContext();
    if (!ctx) return {};
    return std::make_unique<Carnage::CarnageBot>(std::move(indices), team, std::move(name), ctx);
}

class CarnageBotManager final : public rlbot::BotManagerBase {
public:
    CarnageBotManager() noexcept
        : rlbot::BotManagerBase(false, SpawnBot)
    {
    }
};

std::filesystem::path ResolvePolicyPath(const std::filesystem::path& exeDir) {
    std::error_code ec;
    for (const auto& candidate : {
        exeDir / "POLICY.lt",
        exeDir.parent_path() / "POLICY.lt",
        std::filesystem::current_path(ec) / "POLICY.lt",
        std::filesystem::current_path(ec) / "rlbot" / "POLICY.lt"
    }) {
        if (std::filesystem::is_regular_file(candidate, ec))
            return candidate;
    }
    return exeDir.parent_path() / "POLICY.lt";
}

} // namespace

int main(int argc, char** argv) {
    std::error_code ec;
    std::filesystem::path exeDir = std::filesystem::current_path(ec);
    if (argc > 0 && argv[0]) {
        const auto p = std::filesystem::weakly_canonical(argv[0], ec);
        if (!ec && p.has_parent_path()) {
            exeDir = p.parent_path();
        } else {
            const std::filesystem::path raw(argv[0]);
            if (raw.has_parent_path())
                exeDir = raw.parent_path();
        }
    }

    const auto policyPath = ResolvePolicyPath(exeDir);
    auto ctx = std::make_shared<Carnage::SharedBotContext>();
    ctx->policy = std::make_shared<Carnage::CarnagePolicy>();

    try {
        torch::set_num_threads(1);
        ctx->policy->Load(policyPath);
    } catch (const std::exception& e) {
        std::cerr << "Carnage New startup error: " << e.what() << '\n';
        return EXIT_FAILURE;
    }

    if (argc > 1 && std::strcmp(argv[1], "--smoke-test") == 0) {
        Carnage::GameState gs{};
        gs.ball.pos = { 0.f, 0.f, 93.f };
        Carnage::PlayerState p0{};
        p0.carId = 1;
        p0.team = 0;
        p0.pos = { 0.f, -2048.f, 17.f };
        p0.boost = 33.f;
        p0.isOnGround = true;
        p0.hasFlipOrJump = true;
        Carnage::PlayerState p1{};
        p1.carId = 2;
        p1.team = 1;
        p1.pos = { 0.f, 2048.f, 17.f };
        p1.boost = 33.f;
        p1.isOnGround = true;
        p1.hasFlipOrJump = true;
        gs.players = { p0, p1 };
        const Carnage::Action a = ctx->policy->InferAction(gs.players[0], gs);
        std::cout << "Smoke test OK: policy=" << policyPath.string()
                  << " throttle=" << a.throttle << " steer=" << a.steer
                  << " boost=" << a.boost << '\n';
        return EXIT_SUCCESS;
    }

    SpawnContext() = ctx;

    const char* envHost = std::getenv("RLBOT_SERVER_IP");
    const char* serverHost = (envHost && *envHost) ? envHost : "127.0.0.1";

    const char* envPort = std::getenv("RLBOT_SERVER_PORT");
    const char* serverPort = (envPort && *envPort) ? envPort : "23234";

    std::string agentId = "vfxjamer/carnage-new/v1";
    if (const char* envId = std::getenv("RLBOT_AGENT_ID"); envId && *envId) {
        agentId = envId;
    } else {
        for (const auto& cfgPath : {
            exeDir / "bot.toml",
            exeDir.parent_path() / "bot.toml",
            exeDir.parent_path().parent_path() / "bot.toml"
        }) {
            if (auto maybeId = ReadAgentIdFromBotToml(cfgPath)) {
                agentId = *maybeId;
                break;
            }
        }
    }

    CarnageBotManager manager;
    if (!manager.connect(serverHost, serverPort, agentId.c_str(), false)) {
        std::cerr << "Carnage New failed to connect to RLBot server at "
                  << serverHost << ':' << serverPort << '\n';
        return EXIT_FAILURE;
    }

    return EXIT_SUCCESS;
}
