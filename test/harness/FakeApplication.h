/*
 * PLUG - software to operate Fender Mustang amplifier
 *        Linux replacement for Fender FUSE software
 *
 * Copyright (C) 2017-2026  offa
 * Copyright (C) 2010-2016  piorekf <piorek@piorekf.org>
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

#include "core/Control.h"
#include "core/DeviceState.h"
#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace plug::test
{
    struct FakeConnectionState
    {
        bool open{true};
        int closeCalls{0};
    };


    class FakeConnection final : public core::TransportConnection
    {
    public:
        explicit FakeConnection(std::shared_ptr<FakeConnectionState> state,
                                core::ErrorKind unusedErrorKind = core::ErrorKind::internal);

        core::Result<std::size_t> write(std::span<const core::Byte> data, const core::CancellationToken& cancellation) override;
        core::Result<core::ByteBuffer> read(std::size_t maxSize, const core::CancellationToken& cancellation) override;
        core::Status close() override;
        [[nodiscard]] bool isOpen() const noexcept override;

    private:
        std::shared_ptr<FakeConnectionState> state_;
        core::ErrorKind unusedErrorKind_;
    };


    class FakeTransport final : public core::Transport
    {
    public:
        core::Result<std::vector<core::DeviceInfo>> discover(const core::CancellationToken& cancellation) override;
        core::Result<std::unique_ptr<core::TransportConnection>> open(const core::DeviceInfo& device,
                                                                      const core::InterfaceConfig& configuration,
                                                                      const core::CancellationToken& cancellation) override;

        std::function<core::Result<std::vector<core::DeviceInfo>>()> onDiscover;
        std::function<core::Result<std::unique_ptr<core::TransportConnection>>()> onOpen;
        int discoverCalls{0};
        int openCalls{0};
        std::vector<core::InterfaceConfig> openedConfigurations;
        std::vector<std::shared_ptr<FakeConnectionState>> connectionStates;
        core::ErrorKind unusedErrorKind{core::ErrorKind::internal};
    };


    struct FakeProtocolScript
    {
        std::function<core::Result<core::DeviceState>(const core::CancellationToken&, const core::ProgressCallback&)> onRead;
        std::function<core::Status(std::span<const core::ControlChange>, const core::CancellationToken&, const core::ProgressCallback&)> onApply;
        std::function<core::Status()> onClose;
        core::DeviceState initialState;
        int readCalls{0};
        int applyCalls{0};
        int closeCalls{0};
        std::vector<std::vector<core::ControlChange>> appliedBatches;
        bool emitProgress{false};
        std::string readProgressMessage{"fake read"};
        std::string applyProgressMessage{"fake apply"};
    };


    class FakeProtocolSession final : public core::ProtocolSession
    {
    public:
        explicit FakeProtocolSession(std::shared_ptr<FakeProtocolScript> script);

        core::Result<core::DeviceState> readState(const core::CancellationToken& cancellation,
                                                  const core::ProgressCallback& progress) override;
        core::Status applyChanges(std::span<const core::ControlChange> changes,
                                  const core::CancellationToken& cancellation,
                                  const core::ProgressCallback& progress) override;
        core::Status close() override;

    private:
        std::shared_ptr<FakeProtocolScript> script_;
    };


    class FakeProtocolFamily final : public core::ProtocolFamily
    {
    public:
        FakeProtocolFamily(core::DeviceProfile profileValue, std::shared_ptr<FakeProtocolScript> scriptValue);

        [[nodiscard]] std::optional<core::DeviceProfile> matchProfile(const core::DeviceInfo& device) const override;
        core::Result<std::unique_ptr<core::ProtocolSession>> openSession(const core::DeviceInfo& device,
                                                                         const core::DeviceProfile& profileValue,
                                                                         core::TransportConnection& transport,
                                                                         const core::CancellationToken& cancellation,
                                                                         const core::ProgressCallback& progress) override;

        core::DeviceProfile profile;
        std::shared_ptr<FakeProtocolScript> script;
        int openCalls{0};
    };
}
