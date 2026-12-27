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

#include "core/Error.h"
#include "core/Profile.h"
#include "core/Progress.h"
#include "core/Transport.h"
#include "data_structs.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace plug::test::sim
{
    enum class TransferKind
    {
        read,
        write
    };


    struct SimulatedFault
    {
        enum class Kind
        {
            timeout,
            disconnected,
            transport,
            shortTransfer,
            endOfData,
            malformedPacket
        };

        Kind kind{Kind::transport};
        std::string message;
        std::size_t bytes{0};

        SimulatedFault() = default;

        SimulatedFault(Kind kindValue, std::string messageValue = {}, std::size_t bytesValue = 0)
            : kind(kindValue), message(std::move(messageValue)), bytes(bytesValue)
        {
        }
    };


    struct SimulatedState
    {
        amp_settings amp{};
        std::array<fx_pedal_settings, 4> effects{
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
        };
        std::string presetName{"Simulated Preset"};
    };


    struct ConnectionRecord
    {
        core::InterfaceConfig configuration;
        bool open{true};
        std::size_t readCalls{0};
        std::size_t writeCalls{0};
        std::size_t closeCalls{0};
        std::vector<core::ByteBuffer> writtenPackets;
    };


    class SimulatedMustangTransport final : public core::Transport
    {
    public:
        struct Shared;

        SimulatedMustangTransport();
        explicit SimulatedMustangTransport(core::DeviceInfo device);

        void setState(amp_settings amp, std::array<fx_pedal_settings, 4> effects, std::string presetName);
        void setFault(TransferKind kind, std::size_t callIndex, SimulatedFault fault);
        void clearFaults();
        void setTransferHook(std::function<void(TransferKind, std::size_t, const core::CancellationToken&)> hook);

        core::Result<std::vector<core::DeviceInfo>> discover(const core::CancellationToken& cancellation) override;
        core::Result<std::unique_ptr<core::TransportConnection>> open(const core::DeviceInfo& device, const core::InterfaceConfig& configuration, const core::CancellationToken& cancellation) override;

        [[nodiscard]] const core::DeviceInfo& device() const noexcept;
        [[nodiscard]] const core::DeviceProfile& profile() const noexcept;
        [[nodiscard]] const SimulatedState& state() const noexcept;
        [[nodiscard]] const std::vector<std::shared_ptr<ConnectionRecord>>& connections() const noexcept;

    private:
        std::shared_ptr<Shared> shared_;
        core::DeviceInfo device_;
        core::DeviceProfile profile_;
    };
}
