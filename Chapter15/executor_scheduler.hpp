// executor_scheduler.hpp
// ======================
// A P2300 scheduler over the chapter's executor injection point. Any
// tk::executor, the thread pool, the manual scheduler, or a mock, becomes
// something a std::execution pipeline can schedule onto. It follows
// Chapter 14's asio_scheduler: start() submits, and the submitted work checks
// the receiver's stop token before completing.
//
// Requires NVIDIA stdexec; CMake builds its users only when STDEXEC_FOUND.

#pragma once

#include <exception>
#include <stdexec/execution.hpp>
#include <utility>

#include "async_toolkit.hpp"

namespace ex = stdexec;

class executor_scheduler {
   public:
    using scheduler_concept = ex::scheduler_t;

    explicit executor_scheduler(tk::executor& target) : target_(&target) {}

    bool operator==(const executor_scheduler&) const = default;

    template <class Receiver>
    struct operation {
        tk::executor* target;
        Receiver rcvr;

        void start() & noexcept {
            try {
                target->submit([this] {  // [1]
                    if (ex::get_stop_token(ex::get_env(rcvr)).stop_requested())
                        ex::set_stopped(std::move(rcvr));  // [2]
                    else
                        ex::set_value(std::move(rcvr));
                });
            } catch (...) {
                ex::set_error(std::move(rcvr),
                              std::current_exception());  // [3]
            }
        }
    };

    struct sender {
        using sender_concept = ex::sender_t;
        using completion_signatures =
            ex::completion_signatures<ex::set_value_t(),
                                      ex::set_error_t(std::exception_ptr),
                                      ex::set_stopped_t()>;

        tk::executor* target;

        template <class Receiver>
        operation<Receiver> connect(Receiver rcvr) const {
            return {target, std::move(rcvr)};
        }

        struct env {
            tk::executor* target;
            executor_scheduler query(
                ex::get_completion_scheduler_t<ex::set_value_t>)
                const noexcept {
                return executor_scheduler{*target};
            }
        };
        env get_env() const noexcept { return {target}; }
    };

    sender schedule() const noexcept { return {target_}; }

   private:
    tk::executor* target_;
};
