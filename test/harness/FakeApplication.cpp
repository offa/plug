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

#include "harness/FakeApplication.h"
#include <utility>

namespace plug::test
{
    using namespace core;

    FakeConnection::FakeConnection(std::shared_ptr<FakeConnectionState> state, ErrorKind unusedErrorKind)
        : state_(std::move(state)), unusedErrorKind_(unusedErrorKind)
    {
    }


    Result<std::size_t> FakeConnection::write(std::span<const Byte>, const CancellationToken&)
    {
        return Result<std::size_t>::failure(Error{unusedErrorKind_, "unused"});
    }


    Result<ByteBuffer> FakeConnection::read(std::size_t, const CancellationToken&)
    {
        return Result<ByteBuffer>::failure(Error{unusedErrorKind_, "unused"});
    }


    Status FakeConnection::close()
    {
        ++state_->closeCalls;
        state_->open = false;
        return Status::success();
    }


    bool FakeConnection::isOpen() const noexcept
    {
        return state_->open;
    }


    Result<std::vector<DeviceInfo>> FakeTransport::discover(const CancellationToken&)
    {
        ++discoverCalls;
        if (onDiscover)
        {
            return onDiscover();
        }
        return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{});
    }


    Result<std::unique_ptr<TransportConnection>> FakeTransport::open(const DeviceInfo&,
                                                                     const InterfaceConfig& configuration,
                                                                     const CancellationToken&)
    {
        ++openCalls;
        openedConfigurations.push_back(configuration);
        if (onOpen)
        {
            return onOpen();
        }

        auto state = std::make_shared<FakeConnectionState>();
        connectionStates.push_back(state);
        std::unique_ptr<TransportConnection> connection = std::make_unique<FakeConnection>(state, unusedErrorKind);
        return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
    }


    FakeProtocolSession::FakeProtocolSession(std::shared_ptr<FakeProtocolScript> script)
        : script_(std::move(script))
    {
    }


    Result<DeviceState> FakeProtocolSession::readState(const CancellationToken& cancellation, const ProgressCallback& progress)
    {
        ++script_->readCalls;
        if (script_->emitProgress && progress)
        {
            progress(ProgressUpdate{ProgressPhase::loadingState, script_->readProgressMessage});
        }
        if (script_->onRead)
        {
            return script_->onRead(cancellation, progress);
        }
        return Result<DeviceState>::success(script_->initialState);
    }


    Status FakeProtocolSession::applyChanges(std::span<const ControlChange> changes, const CancellationToken& cancellation, const ProgressCallback& progress)
    {
        ++script_->applyCalls;
        if (script_->emitProgress && progress)
        {
            progress(ProgressUpdate{ProgressPhase::applying, script_->applyProgressMessage});
        }
        script_->appliedBatches.emplace_back(changes.begin(), changes.end());
        if (script_->onApply)
        {
            return script_->onApply(changes, cancellation, progress);
        }
        return Status::success();
    }


    Status FakeProtocolSession::close()
    {
        ++script_->closeCalls;
        if (script_->onClose)
        {
            return script_->onClose();
        }
        return Status::success();
    }


    FakeProtocolFamily::FakeProtocolFamily(DeviceProfile profileValue, std::shared_ptr<FakeProtocolScript> scriptValue)
        : profile(std::move(profileValue)), script(std::move(scriptValue))
    {
    }


    std::optional<DeviceProfile> FakeProtocolFamily::matchProfile(const DeviceInfo& device) const
    {
        if (core::matches(profile, device.vendorId, device.productId))
        {
            return profile;
        }
        return std::nullopt;
    }


    Result<std::unique_ptr<ProtocolSession>> FakeProtocolFamily::openSession(const DeviceInfo&, const DeviceProfile&, TransportConnection&, const CancellationToken&, const ProgressCallback&)
    {
        ++openCalls;
        std::unique_ptr<ProtocolSession> session = std::make_unique<FakeProtocolSession>(script);
        return Result<std::unique_ptr<ProtocolSession>>::success(std::move(session));
    }
}
