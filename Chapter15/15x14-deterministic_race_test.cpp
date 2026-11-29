// 15x14-deterministic_race_test.cpp
// =================================
// Section 3's lost update, replayed on the manual scheduler. 
// Both records read the count before either writes it, on every run, 
// because the scheduler runs queued work in FIFO order on the test thread. 
// The DISABLED_ test fails every time. The fixed version passes every time.
//
//   ./15x14-deterministic_race_test --gtest_also_run_disabled_tests

#include <gtest/gtest.h>

#include "inventory.hpp"
#include "manual_scheduler.hpp"

TEST(LostUpdate, DISABLED_TwoRecordsCountTwo) {
    manual_scheduler sched;
    inventory inv;
    auto a = tk::spawn(record(sched, inv, "apple"));
    auto b = tk::spawn(record(sched, inv, "apple"));
    EXPECT_EQ(sched.pending(), 2u);     // Both started, not run yet
    sched.run_all();
    EXPECT_EQ(inv.counts["apple"], 2);  // Is 1 every time
}

TEST(LostUpdate, FixedRecordsCountTwo) {
    manual_scheduler sched;
    inventory inv;
    auto a = tk::spawn(record_fixed(sched, inv, "apple"));
    auto b = tk::spawn(record_fixed(sched, inv, "apple"));
    sched.run_all();
    EXPECT_EQ(inv.counts["apple"], 2);  // Both updates counted
}

TEST(LostUpdate, StepByStep) {
    manual_scheduler sched;
    inventory inv;
    auto a = tk::spawn(record(sched, inv, "apple"));
    auto b = tk::spawn(record(sched, inv, "apple"));
    sched.run_one();                            // [1] Task a reads 0 and suspends
    sched.run_one();                            // [2] Task b reads 0 and suspends
    sched.run_one();                            // [3] Task a writes 1
    EXPECT_EQ(inv.counts["apple"], 1);
    sched.run_one();                            // [4] Task b writes 0 + 1
    EXPECT_EQ(inv.counts["apple"], 1); // The update from a is lost
    EXPECT_EQ(sched.pending(), 0u);    // Both tasks have finished
}
