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

#include <atomic>
#include <functional>
#include <memory>
#include <string>

namespace plug::core
{
    enum class ProgressPhase
    {
        connecting,
        loadingState,
        applying,
        disconnecting
    };


    struct ProgressUpdate
    {
        ProgressPhase phase{ProgressPhase::loadingState};
        std::string step;
    };


    using ProgressCallback = std::function<void(const ProgressUpdate&)>;


    class CancellationToken
    {
    public:
        CancellationToken();

        void requestCancellation() const noexcept;
        [[nodiscard]] bool isCancellationRequested() const noexcept;

    private:
        std::shared_ptr<std::atomic_bool> cancelled_;
    };
}
