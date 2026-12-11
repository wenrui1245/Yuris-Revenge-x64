// SPDX-License-Identifier: GPL-3.0-or-later
// Link the actual x64 skirmish and session objects with check_skirmish_seed_preparation.ps1.
#define INCLUDE_COM
#include "always.h"
#include "geometry.h"
#include "_rand.h"
#include "globals.h"
#include "mplayer.h"
#include "scenario.h"
#include "session.h"
#include "skirmish_seed.h"

#include <array>
#include <cstdio>
#include <cstring>

namespace {

constexpr int Random = -2;
constexpr int Inactive = -1;
constexpr int ExplicitCountry = 8;
constexpr int ExplicitColor = 6;
constexpr int ExplicitStart = 1;
constexpr int ExplicitTeam = 2;
constexpr std::uint32_t FixedSeed = 0;

bool Check(bool ok, const char* message)
{
    if (!ok) std::fprintf(stderr, "FAIL: %s\n", message);
    return ok;
}

struct RandomState {
    unsigned long long scenario;
    unsigned long long nonCritical;
    int matchSeed;
    bool operator==(const RandomState&) const = default;
};

RandomState ObserveRandom()
{
    return {Scen->RandomNumber.Diagnostic_State_Hash(),
        NonCriticalRandomNumber.Diagnostic_State_Hash(), Seed};
}

using Slot = std::array<int, 5>;

Slot ReadAI(const AISlotsType& ai, int index)
{
    return {ai.Difficulties[index], ai.Countries[index], ai.Colors[index],
        ai.Starts[index], ai.Allies[index]};
}

bool InRange(int value, int count)
{
    return value >= 0 && value < count;
}

struct Preparation {
    std::array<int, 4> human;
    std::array<Slot, 8> ai;
    bool operator==(const Preparation&) const = default;
};

Preparation ObservePreparation()
{
    const NodeNameType& human = *Session.Players[0];
    Preparation result{{human.Slot.Country, human.Slot.ColorIdx, human.Slot.Start, human.Slot.Team}, {}};
    for (int slot = 0; slot < 8; ++slot) result.ai[slot] = ReadAI(Session.Options.AISlots, slot);
    return result;
}

bool CheckPreparedSlots(const Preparation& result)
{
    const auto& human = result.human;
    const auto& randomAI = result.ai[1];
    const Slot inactive{Inactive, Inactive, Inactive, Inactive, Inactive};
    if (!Check(InRange(human[0], 10) && InRange(human[1], 8)
            && human[2] == ExplicitStart && human[3] == ExplicitTeam,
            "human random choices are valid and explicit choices survive")
        || !Check(Session.FUN_0069B700() == Random && Session.FUN_0069B720() == Random,
            "random human preferences are preserved")
        || !Check(randomAI[0] == 1 && InRange(randomAI[1], 10) && InRange(randomAI[2], 8)
            && randomAI[3] == Random && randomAI[4] == Inactive,
            "AI country and color resolve while the random start remains for match loading")
        || !Check(result.ai[2] == Slot{2, ExplicitCountry, ExplicitColor, 2, 3},
            "explicit AI choices survive")
        || !Check(human[1] != randomAI[2] && human[1] != ExplicitColor
            && randomAI[2] != ExplicitColor, "colors are distinct and respect reserved colors")) return false;

    for (int slot : {0, 3, 4, 5, 6, 7}) {
        if (!Check(result.ai[slot] == inactive, "inactive slot is cleared")) return false;
    }
    return true;
}

bool Run(bool reopen)
{
    static ScenarioClass scenario;
    Scen = &scenario;
    Session.Type = GAME_SKIRMISH;
    std::strcpy(Session.Handle, "Seed check");
    Seed = reopen ? 9821 : 17;
    NonCriticalRandomNumber = reopen ? 121U : 31U;
    Scen->RandomNumber = reopen ? 23U : 471U;

    auto input = SkirmishSeed::EmptyAISlots();
    input.Difficulties[1] = 1;
    input.Countries[1] = Random;
    input.Colors[1] = Random;
    input.Starts[1] = Random;
    input.Difficulties[2] = 2;
    input.Countries[2] = ExplicitCountry;
    input.Colors[2] = ExplicitColor;
    input.Starts[2] = 2;
    input.Allies[2] = 3;

    if (reopen) {
        auto cancelled = input;
        cancelled.Difficulties[7] = 0;
        cancelled.Countries[7] = 5;
        cancelled.Colors[7] = 7;
        cancelled.Starts[7] = 3;
        cancelled.Allies[7] = 1;

        const auto before = ObserveRandom();
        SkirmishSeed::PrepareSlots(cancelled, Random, Random, 3, 1, std::nullopt);
        const auto after = ObserveRandom();
        if (!Check(after.scenario != before.scenario && after.nonCritical == before.nonCritical
                && after.matchSeed == before.matchSeed, "Back uses only the existing preparation stream")
            || !Check(Session.Players.Count() == 1 && Session.Players[0]->Slot.Start == 3
                && ReadAI(Session.Options.AISlots, 7) == Slot{0, 5, 7, 3, 1},
                "cancelled preparation leaves a human and a slot to replace on reopen")) return false;
    }

    const auto originalState = ObserveRandom();
    SkirmishSeed::PrepareSlots(input, Random, Random, ExplicitStart, ExplicitTeam, FixedSeed);
    if (!Check(ObserveRandom() == originalState, "fixed preparation restores RNG and match seed")
        || !Check(Session.Players.Count() == 1, "preparation has exactly one human")) return false;
    const auto seeded = ObservePreparation();
    if (!CheckPreparedSlots(seeded)) return false;

    // Follow the same native preparation with a matching unseeded stream as the reference.
    Scen->RandomNumber = FixedSeed;
    const auto control = ObserveRandom();
    SkirmishSeed::PrepareSlots(input, Random, Random, ExplicitStart, ExplicitTeam, std::nullopt);
    const auto next = ObserveRandom();
    if (!Check(next.scenario != control.scenario && next.nonCritical == control.nonCritical
            && next.matchSeed == control.matchSeed, "unseeded preparation advances the existing RNG")
        || !Check(Session.Players.Count() == 1 && ObservePreparation() == seeded,
            "seeded choices match native preparation started with that seed")) return false;

    constexpr int humanCountry = 4;
    constexpr int humanColor = 3;
    for (const auto seed : {std::optional<std::uint32_t>{12345}, std::optional<std::uint32_t>{}}) {
        SkirmishSeed::PrepareSlots(input, humanCountry, humanColor, ExplicitStart, ExplicitTeam, seed);
        if (!Check(Session.Players.Count() == 1, "explicit preparation has exactly one human")) return false;
        const auto& human = *Session.Players[0];
        if (!Check(human.Slot.Country == humanCountry
                && human.Slot.ColorIdx == humanColor && human.Slot.SpectatorFlag == 0
                && Session.FUN_0069B700() == humanCountry && Session.FUN_0069B720() == humanColor,
                "explicit human country and color survive with or without a seed")
            || !Check(Session.Options.AISlots.Colors[1] != humanColor,
                "a random AI color does not overwrite an explicit human color")) return false;
    }

    std::printf("PREPARED");
    for (const int value : seeded.human) std::printf(" %d", value);
    for (const auto& slot : seeded.ai) {
        for (const int value : slot) std::printf(" %d", value);
    }
    std::printf("\n");
    return true;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc != 2 || (std::strcmp(argv[1], "fresh") != 0 && std::strcmp(argv[1], "reopen") != 0)) return 2;
    const bool ok = Run(std::strcmp(argv[1], "reopen") == 0);
    Clear_Vector(&Session.Players);
    Scen = nullptr;
    return ok ? 0 : 1;
}
