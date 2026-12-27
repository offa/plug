/*
 * PLUG - software to operate Fender Mustang amplifier
 *        Linux replacement for Fender FUSE software
 *
 * Copyright (C) 2017-2026  offa
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "app/Executor.h"
#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace plug::app
{
    void ManualExecutor::post(std::function<void()> task)
    {
        tasks_.push_back(std::move(task));
    }


    bool ManualExecutor::runNext()
    {
        if (tasks_.empty())
        {
            return false;
        }
        auto task = std::move(tasks_.front());
        tasks_.pop_front();
        task();
        return true;
    }


    void ManualExecutor::runAll()
    {
        while (runNext())
        {
        }
    }


    std::size_t ManualExecutor::pending() const noexcept
    {
        return tasks_.size();
    }


    struct WorkerExecutor::Impl
    {
        Impl()
            : worker([this]
                     { run(); })
        {
        }

        ~Impl()
        {
            {
                std::lock_guard lock{mutex};
                stopping = true;
            }
            condition.notify_all();
            if (worker.joinable())
            {
                worker.join();
            }
        }

        void post(std::function<void()> task)
        {
            {
                std::lock_guard lock{mutex};
                if (stopping)
                {
                    return;
                }
                tasks.push_back(std::move(task));
            }
            condition.notify_one();
        }

        void run()
        {
            for (;;)
            {
                std::function<void()> task;
                {
                    std::unique_lock lock{mutex};
                    condition.wait(lock, [this]
                                   { return stopping || !tasks.empty(); });
                    if (tasks.empty() && stopping)
                    {
                        return;
                    }
                    task = std::move(tasks.front());
                    tasks.pop_front();
                }
                task();
            }
        }

        std::mutex mutex;
        std::condition_variable condition;
        std::deque<std::function<void()>> tasks;
        bool stopping{false};
        std::thread worker;
    };


    WorkerExecutor::WorkerExecutor()
        : impl_(std::make_unique<Impl>())
    {
    }


    WorkerExecutor::~WorkerExecutor() = default;


    void WorkerExecutor::post(std::function<void()> task)
    {
        impl_->post(std::move(task));
    }
}
