#include "../app/src/main/cpp/challenge.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
    constexpr float length = 800.f;
    Challenge::Run run(Challenge::SPRINT, 0);
    run.step(Challenge::SPRINT, 1.f, 95.f, 10.f, length, false, false, 10.f, 0.f);
    assert(run.gates == 0 && run.remaining == 23.f);
    run.step(Challenge::SPRINT, 1.f, 105.f, -10.f, length, true, false, -10.f, 0.f);
    assert(run.gates == 0 && run.remaining == 22.f);
    for (int gate = 1; gate <= Challenge::GATES; ++gate) {
        const float previous = run.remaining;
        run.step(Challenge::SPRINT, 1.f, gate * 100.f - 5.f, 10.f, length, true, false, 10.f, 0.f);
        assert(run.gates == gate);
        assert(run.remaining == previous - 1.f + (gate < Challenge::GATES ? 5.f : 0.f));
        assert(run.done == (gate == Challenge::GATES));
    }
    const float finished = run.remaining;
    run.step(Challenge::SPRINT, 5.f, 95.f, 10.f, length, true, false, 10.f, 0.f);
    assert(run.gates == Challenge::GATES && run.remaining == finished);
    Challenge::Run timeout(Challenge::SPRINT);
    timeout.remaining = 0.5f;
    timeout.step(Challenge::SPRINT, 1.f, 95.f, 10.f, length, true, false, 10.f, 0.f);
    assert(timeout.done && timeout.gates == 0 && timeout.remaining == 0.f);
    std::puts("PASS: checkpoint direction, road position, bonus, final gate and timeout");
}
