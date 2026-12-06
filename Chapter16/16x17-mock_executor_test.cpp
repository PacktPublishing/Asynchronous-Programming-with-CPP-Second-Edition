// 16x17-mock_executor_test.cpp
// ============================
// GMock on the executor injection point. 
// handle_request() must read on the I/O executor, compute on the CPU 
// executor, and write the reply back on the I/O executor. 
// The mocks record every hop and forward the work to a manual scheduler, 
// so the task really runs and the test can assert the result and the
// route it took, in order.

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <functional>
#include <utility>

#include "async_toolkit.hpp"
#include "manual_scheduler.hpp"

using testing::InSequence;
using testing::StrictMock;

class mock_executor : public tk::executor {
   public:
    MOCK_METHOD(void, submit, (std::function<void()> work), (override));
};

tk::task<int> handle_request(tk::executor& io, tk::executor& cpu, int payload) {
    co_await tk::schedule_on(io);         // Read the request
    co_await tk::schedule_on(cpu);        // Parse and compute
    int reply = payload * 2;
    co_await tk::schedule_on(io);         // Write the reply
    co_return reply;
}

TEST(MockExecutor, ReadsOnIoComputesOnCpuRepliesOnIo) {
    manual_scheduler runner;
    auto forward = [&](std::function<void()> work) {
        runner.submit(std::move(work));
    };

    StrictMock<mock_executor> io, cpu;
    {
        InSequence order;                     // [1] The route, in order
        EXPECT_CALL(io, submit).WillOnce(forward);
        EXPECT_CALL(cpu, submit).WillOnce(forward);
        EXPECT_CALL(io, submit).WillOnce(forward);
    }

    auto reply = tk::spawn(handle_request(io, cpu, 21));
    EXPECT_EQ(runner.run_all(), 3u);  // [2] Exactly three hops
    EXPECT_EQ(reply.get(), 42);
}
