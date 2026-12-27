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

#pragma once

#include <cstddef>
#include <deque>
#include <functional>
#include <memory>

namespace plug::app
{
    class Executor
    {
    public:
        virtual ~Executor() = default;

        virtual void post(std::function<void()> task) = 0;
    };


    class InlineExecutor final : public Executor
    {
    public:
        void post(std::function<void()> task) override
        {
            task();
        }
    };


    class ManualExecutor final : public Executor
    {
    public:
        void post(std::function<void()> task) override;
        bool runNext();
        void runAll();
        [[nodiscard]] std::size_t pending() const noexcept;

    private:
        std::deque<std::function<void()>> tasks_;
    };


    class WorkerExecutor final : public Executor
    {
    public:
        WorkerExecutor();
        ~WorkerExecutor() override;

        WorkerExecutor(const WorkerExecutor&) = delete;
        WorkerExecutor& operator=(const WorkerExecutor&) = delete;

        void post(std::function<void()> task) override;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
