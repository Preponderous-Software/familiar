// The play milestones the browser game announces: each one once, at the tick
// the autopilot's night first reaches it, and none for what a loaded save had.
#include <cstdio>
#include <string>
#include <vector>

#include "check.h"
#include "sim/autopilot.h"
#include "sim/milestones.h"

using namespace familiar;

int main() {
    World w = newWorld(1);
    Milestones milestones;
    CHECK(milestonesReached(w) == 0);
    std::vector<std::string> said;
    std::vector<World> at;
    const auto announce = [&](const char* id) {
        said.push_back(id);
        at.push_back(w);
        std::printf("%s at %s\n", id, clockText(w).c_str());
    };
    for (int64_t t = 0; t < kPlaythroughLimit && !playthroughDone(w); ++t) {
        const World before = w;
        const size_t told = said.size();
        tick(w, autopilot(w));
        milestones.watch(milestonesReached(w), announce);
        // Nothing is told a tick early.
        if (said.size() > told) CHECK((milestonesReached(before) & milestonesReached(w)) != milestonesReached(w));
    }
    CHECK(playthroughDone(w));
    const std::vector<std::string> all(std::begin(kMilestoneIds), std::end(kMilestoneIds));
    CHECK(said == all);
    if (said != all) {
        TEST_MAIN_END();
    }
    CHECK(at[0].costume != Costume::None && at[0].candy == 0);
    CHECK(at[1].candy > 0);
    CHECK(at[2].form == Form::Cat);
    CHECK(at[3].cider && !at[3].offered);
    CHECK(at[4].smoke != SmokeState::Lost && at[4].homeTick < 0);
    CHECK(at[5].homeTick >= 0);

    // A new night in the same sitting says nothing twice.
    milestones.watch(milestonesReached(newWorld(1)), announce);
    milestones.watch(milestonesReached(w), announce);
    CHECK(said.size() == all.size());

    // A loaded save announces only what comes after it.
    Milestones resumed;
    resumed.start(milestonesReached(at[3]));
    std::vector<std::string> later;
    resumed.watch(milestonesReached(at[3]), [&](const char* id) { later.push_back(id); });
    CHECK(later.empty());
    resumed.watch(milestonesReached(w), [&](const char* id) { later.push_back(id); });
    CHECK(later == std::vector<std::string>(all.begin() + 4, all.end()));
    TEST_MAIN_END();
}
