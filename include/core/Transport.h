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
#include "core/Progress.h"
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace plug::core
{
    using Byte = std::uint8_t;
    using ByteBuffer = std::vector<Byte>;


    struct DeviceInfo
    {
        std::string id;
        std::string displayName;
        std::uint16_t vendorId{0};
        std::uint16_t productId{0};
    };


    struct InterfaceConfig
    {
        std::uint8_t interfaceNumber{0};
        std::uint8_t endpointIn{0};
        std::uint8_t endpointOut{0};
        std::chrono::milliseconds transferTimeout{0};
    };


    class TransportConnection
    {
    public:
        virtual ~TransportConnection() = default;

        virtual Result<std::size_t> write(std::span<const Byte> data, const CancellationToken& cancellation) = 0;
        virtual Result<ByteBuffer> read(std::size_t maxSize, const CancellationToken& cancellation) = 0;
        virtual Status close() = 0;
        [[nodiscard]] virtual bool isOpen() const noexcept = 0;
    };


    class Transport
    {
    public:
        virtual ~Transport() = default;

        virtual Result<std::vector<DeviceInfo>> discover(const CancellationToken& cancellation) = 0;
        virtual Result<std::unique_ptr<TransportConnection>> open(const DeviceInfo& device, const InterfaceConfig& configuration, const CancellationToken& cancellation) = 0;
    };
}
