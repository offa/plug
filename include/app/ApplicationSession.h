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

#include "app/Executor.h"
#include "core/Control.h"
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace plug::app
{
    using SessionId = std::uint64_t;


    enum class ConnectionState
    {
        disconnected,
        connecting,
        loading,
        ready,
        applying,
        disconnecting,
        error
    };


    [[nodiscard]] constexpr bool isConnectedState(ConnectionState state) noexcept
    {
        switch (state)
        {
            case ConnectionState::ready:
            case ConnectionState::applying:
                return true;
            case ConnectionState::disconnected:
            case ConnectionState::connecting:
            case ConnectionState::loading:
            case ConnectionState::disconnecting:
            case ConnectionState::error:
                return false;
        }
        return false;
    }


    [[nodiscard]] constexpr bool isTransitioningState(ConnectionState state) noexcept
    {
        switch (state)
        {
            case ConnectionState::connecting:
            case ConnectionState::loading:
            case ConnectionState::disconnecting:
                return true;
            case ConnectionState::disconnected:
            case ConnectionState::ready:
            case ConnectionState::applying:
            case ConnectionState::error:
                return false;
        }
        return false;
    }


    enum class OperationKind
    {
        connect,
        apply,
        reload,
        disconnect
    };


    struct SessionSnapshot
    {
        SessionId session{0};
        ConnectionState state{ConnectionState::disconnected};
        std::optional<core::DeviceInfo> device;
        std::optional<core::DeviceProfile> profile;
        std::optional<core::DeviceState> deviceState;
        std::optional<core::Error> lastError;
        std::vector<core::ControlChange> unappliedChanges;
    };


    struct SessionProgress
    {
        SessionId session{0};
        core::ProgressUpdate update;
    };


    struct OperationResult
    {
        SessionId session{0};
        OperationKind kind{OperationKind::connect};
        core::Status status{core::Status::success()};
    };


    struct ApplicationListener
    {
        std::function<void(const SessionSnapshot&)> onSnapshot;
        std::function<void(const SessionProgress&)> onProgress;
        std::function<void(const OperationResult&)> onOperation;
    };


    class ApplicationSession
    {
    public:
        ApplicationSession(Executor& executor, core::Transport& transport, std::vector<core::ProtocolFamily*> protocolFamilies, ApplicationListener listener = {});
        ~ApplicationSession();

        ApplicationSession(const ApplicationSession&) = delete;
        ApplicationSession& operator=(const ApplicationSession&) = delete;

        void connect(core::DeviceInfo device);
        void connect();
        void disconnect();

        void setListener(ApplicationListener listener);

        void submitControlChange(core::ControlChange change);
        void submitControlChanges(std::vector<core::ControlChange> changes);
        void cancelPendingChanges();
        void retryPendingChanges();
        void reload();

        [[nodiscard]] SessionSnapshot snapshot() const;

    private:
        struct Impl;
        std::unique_ptr<Impl> impl_;
    };
}
