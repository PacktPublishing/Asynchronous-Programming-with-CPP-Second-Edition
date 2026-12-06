// manual_scheduler.hpp
// ====================
// A deterministic executor for tests. submit() only queues; nothing runs until
// the test calls run_one(), run_nth(), or run_all() on its own thread, so the
// test decides every interleaving and a hang is visible as pending() == 0 with
// the work unfinished.

#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <utility>

#include "async_toolkit.hpp"

class manual_scheduler final : public tk::executor {
   public:
    void submit(std::function<void()> work) override {
        queue_.push_back(std::move(work));
    }

    bool run_one() { return run_nth(0); }

    bool run_nth(std::size_t i) {  // Run the i-th queued item
        if (i >= queue_.size()) return false;
        auto work = std::move(queue_[i]);
        queue_.erase(queue_.begin() + static_cast<std::ptrdiff_t>(i));
        work();
        tk::current = &tk::thread_default;  // As the thread pool does
        return true;
    }

    std::size_t run_all() {
        std::size_t n = 0;
        while (run_one()) ++n;
        return n;
    }

    std::size_t pending() const noexcept { return queue_.size(); }

   private:
    std::deque<std::function<void()>> queue_;
};
