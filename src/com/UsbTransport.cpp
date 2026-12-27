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

#include "com/UsbTransport.h"
#include "com/UsbContext.h"
#include "com/UsbDevice.h"
#include "com/UsbException.h"
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iomanip>
#include <libusb-1.0/libusb.h>
#include <memory>
#include <span>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace plug::com
{
    namespace
    {
        using core::Byte;
        using core::ByteBuffer;
        using core::CancellationToken;
        using core::DeviceInfo;
        using core::Error;
        using core::ErrorKind;
        using core::InterfaceConfig;
        using core::Result;
        using core::Status;
        using core::TransportConnection;

        ErrorKind kindForUsbError(int errorCode) noexcept
        {
            switch (errorCode)
            {
                case LIBUSB_ERROR_TIMEOUT:
                    return ErrorKind::timeout;
                case LIBUSB_ERROR_NO_DEVICE:
                    return ErrorKind::disconnected;
                default:
                    return ErrorKind::transport;
            }
        }

        Error mapUsbError(const usb::UsbException& exception, const std::string& action)
        {
            return Error{kindForUsbError(exception.code()),
                         action + ": " + exception.name() + " (" + exception.message() + ")"};
        }

        std::string hexId(std::uint16_t value)
        {
            std::ostringstream out;
            out << std::hex << std::setw(4) << std::setfill('0') << value;
            return out.str();
        }

        std::string makeDeviceId(std::uint16_t vendorId, std::uint16_t productId, std::size_t ordinal)
        {
            return "usb:" + hexId(vendorId) + ":" + hexId(productId) + ":" + std::to_string(ordinal);
        }

        std::vector<DeviceInfo> describeDevices(const std::vector<usb::Device>& devices)
        {
            std::vector<DeviceInfo> infos;
            infos.reserve(devices.size());

            for (const auto& device : devices)
            {
                const auto vendorId = device.vendorId();
                const auto productId = device.productId();
                std::size_t ordinal = 0;
                for (const auto& info : infos)
                {
                    if (info.vendorId == vendorId && info.productId == productId)
                    {
                        ++ordinal;
                    }
                }

                DeviceInfo info;
                info.id = makeDeviceId(vendorId, productId, ordinal);
                info.displayName = "USB device " + info.id;
                info.vendorId = vendorId;
                info.productId = productId;
                infos.push_back(std::move(info));
            }

            return infos;
        }

        class UsbTransportConnection final : public TransportConnection
        {
        public:
            UsbTransportConnection(usb::Device device, InterfaceConfig configuration)
                : device_(std::move(device)),
                  configuration_(configuration)
            {
            }

            void open()
            {
                device_.open(configuration_.interfaceNumber);
            }

            Result<std::size_t> write(std::span<const Byte> data, const CancellationToken& cancellation) override
            {
                if (cancellation.isCancellationRequested())
                {
                    return Result<std::size_t>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
                }
                if (!device_.isOpen())
                {
                    return Result<std::size_t>::failure(Error{ErrorKind::disconnected, "USB device is not open"});
                }

                try
                {
                    std::vector<Byte> buffer{data.begin(), data.end()};
                    const auto written = device_.write(configuration_.endpointOut, buffer.data(), buffer.size(), configuration_.transferTimeout);
                    return Result<std::size_t>::success(written);
                }
                catch (const usb::UsbException& exception)
                {
                    return Result<std::size_t>::failure(mapUsbError(exception, "USB write failed"));
                }
                catch (const std::exception& exception)
                {
                    return Result<std::size_t>::failure(Error{ErrorKind::internal, std::string{"USB write failed: "} + exception.what()});
                }
            }

            Result<ByteBuffer> read(std::size_t maxSize, const CancellationToken& cancellation) override
            {
                if (cancellation.isCancellationRequested())
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
                }
                if (!device_.isOpen())
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::disconnected, "USB device is not open"});
                }

                try
                {
                    return Result<ByteBuffer>::success(device_.receive(configuration_.endpointIn, maxSize, configuration_.transferTimeout));
                }
                catch (const usb::UsbException& exception)
                {
                    return Result<ByteBuffer>::failure(mapUsbError(exception, "USB read failed"));
                }
                catch (const std::exception& exception)
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::internal, std::string{"USB read failed: "} + exception.what()});
                }
            }

            Status close() override
            {
                try
                {
                    device_.close();
                    return Status::success();
                }
                catch (const usb::UsbException& exception)
                {
                    return Status::failure(mapUsbError(exception, "USB close failed"));
                }
                catch (const std::exception& exception)
                {
                    return Status::failure(Error{ErrorKind::internal, std::string{"USB close failed: "} + exception.what()});
                }
            }

            bool isOpen() const noexcept override
            {
                return device_.isOpen();
            }

        private:
            usb::Device device_;
            InterfaceConfig configuration_;
        };
    }


    Result<std::vector<DeviceInfo>> UsbTransport::discover(const CancellationToken& cancellation)
    {
        if (cancellation.isCancellationRequested())
        {
            return Result<std::vector<DeviceInfo>>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
        }

        try
        {
            const auto devices = usb::listDevices();
            return Result<std::vector<DeviceInfo>>::success(describeDevices(devices));
        }
        catch (const usb::UsbException& exception)
        {
            return Result<std::vector<DeviceInfo>>::failure(mapUsbError(exception, "USB device discovery failed"));
        }
        catch (const std::exception& exception)
        {
            return Result<std::vector<DeviceInfo>>::failure(Error{ErrorKind::internal, std::string{"USB device discovery failed: "} + exception.what()});
        }
    }


    Result<std::unique_ptr<TransportConnection>> UsbTransport::open(const DeviceInfo& device, const InterfaceConfig& configuration, const CancellationToken& cancellation)
    {
        if (cancellation.isCancellationRequested())
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
        }

        try
        {
            auto devices = usb::listDevices();
            const auto infos = describeDevices(devices);
            for (std::size_t index = 0; index < infos.size(); ++index)
            {
                if (infos[index].id != device.id)
                {
                    continue;
                }
                if (infos[index].vendorId != device.vendorId || infos[index].productId != device.productId)
                {
                    return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::disconnected, "USB device descriptor mismatch: " + device.id});
                }

                auto connection = std::make_unique<UsbTransportConnection>(std::move(devices[index]), configuration);
                connection->open();
                return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
            }

            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::disconnected, "USB device not found: " + device.id});
        }
        catch (const usb::UsbException& exception)
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(mapUsbError(exception, "USB device open failed"));
        }
        catch (const std::exception& exception)
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::internal, std::string{"USB device open failed: "} + exception.what()});
        }
    }
}
