#pragma once

// Detached background tasks for the Switch.
//
// std::thread::detach() cannot be used here: libnx implements
// __syscall_thread_create/exit/join/self but not __syscall_thread_detach, so
// pthread_detach() returns ENOSYS. std::thread::detach() then throws
// std::system_error, and the temporary thread object's destructor calls
// std::terminate() because the thread is still joinable: the launcher stops
// right after the thread was created. runDetached() keeps the thread object in
// a list instead; a reaper thread joins finished threads, which releases their
// stack and handle through the normal pthread_join path. For the caller it is
// a fire-and-forget background task.

#include "logger.hpp"

#include <atomic>
#include <chrono>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace alkuone {

inline void runDetached(std::function<void()> fn) {
    struct Slot {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    // Leaked on purpose: a static joinable std::thread would call
    // std::terminate() at exit.
    static std::mutex* mutex = new std::mutex();
    static std::vector<Slot>* slots = new std::vector<Slot>();
    static std::thread** reaper = new std::thread*(nullptr);

    auto done = std::make_shared<std::atomic<bool>>(false);
    std::thread t([fn = std::move(fn), done]() {
        try {
            fn();
        } catch (const std::exception& e) {
            addLog(LogSource::LAUNCHER, std::string("Background task error (ignored): ") + e.what());
        } catch (...) {
            addLog(LogSource::LAUNCHER, "Background task error (ignored)");
        }
        done->store(true, std::memory_order_release);
    });

    std::lock_guard<std::mutex> lock(*mutex);
    slots->push_back(Slot{std::move(t), done});
    if (*reaper == nullptr) {
        *reaper = new std::thread([]() {
            for (;;) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
                std::vector<std::thread> finished;
                {
                    std::lock_guard<std::mutex> guard(*mutex);
                    for (auto it = slots->begin(); it != slots->end();) {
                        if (it->done->load(std::memory_order_acquire)) {
                            finished.push_back(std::move(it->thread));
                            it = slots->erase(it);
                        } else {
                            ++it;
                        }
                    }
                }
                for (auto& th : finished) {
                    if (th.joinable()) {
                        th.join();
                    }
                }
            }
        });
    }
}

} // namespace alkuone
