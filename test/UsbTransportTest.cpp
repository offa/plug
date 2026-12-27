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
#include "core/Error.h"
#include "core/Progress.h"
#include "core/Transport.h"
#include "mocks/LibUsbMocks.h"
#include <gmock/gmock.h>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <libusb-1.0/libusb.h>
#include <memory>
#include <span>
#include <vector>

namespace plug::test
{
    using namespace plug::com;
    using namespace plug::core;
    using namespace testing;

    namespace
    {
        class UsbTransportTest : public testing::Test
        {
        protected:
            void SetUp() override
            {
                usbmock = mock::resetUsbMock();
                descriptor.idVendor = 0x1ed8;
                descriptor.idProduct = 0x0005;
                descriptor.iProduct = 0;
            }


            void TearDown() override
            {
                mock::clearUsbMock();
            }


            void expectEnumeration(int times = 1)
            {
                EXPECT_CALL(*usbmock, get_device_list(nullptr, NotNull()))
                    .Times(times)
                    .WillRepeatedly(DoAll(SetArgPointee<1>(list.data()), Return(1)));
                EXPECT_CALL(*usbmock, ref_device(&device))
                    .Times(times)
                    .WillRepeatedly(Return(&device));
                EXPECT_CALL(*usbmock, get_device_descriptor(&device, NotNull()))
                    .Times(times)
                    .WillRepeatedly(DoAll(SetArgPointee<1>(descriptor), Return(LIBUSB_SUCCESS)));
                EXPECT_CALL(*usbmock, free_device_list(_, _)).Times(times);
                EXPECT_CALL(*usbmock, unref_device(&device)).Times(times);
            }


            void expectOpen(const InterfaceConfig& configuration)
            {
                EXPECT_CALL(*usbmock, open(&device, NotNull()))
                    .WillOnce(DoAll(SetArgPointee<1>(&handle), Return(LIBUSB_SUCCESS)));
                EXPECT_CALL(*usbmock, set_auto_detach_kernel_driver(&handle, 1))
                    .WillOnce(Return(LIBUSB_SUCCESS));
                EXPECT_CALL(*usbmock, claim_interface(&handle, configuration.interfaceNumber))
                    .WillOnce(Return(LIBUSB_SUCCESS));
            }


            void expectClose(const InterfaceConfig& configuration)
            {
                EXPECT_CALL(*usbmock, release_interface(&handle, configuration.interfaceNumber))
                    .WillOnce(Return(LIBUSB_SUCCESS));
                EXPECT_CALL(*usbmock, close(&handle));
            }


            [[nodiscard]] DeviceInfo deviceInfo() const
            {
                return DeviceInfo{"usb:1ed8:0005:0", "USB device usb:1ed8:0005:0", 0x1ed8, 0x0005};
            }


            std::unique_ptr<TransportConnection> openConnection(UsbTransport& transport, const InterfaceConfig& configuration)
            {
                expectEnumeration();
                expectOpen(configuration);
                const CancellationToken cancellation;
                auto result = transport.open(deviceInfo(), configuration, cancellation);
                if (!result)
                {
                    ADD_FAILURE() << "Failed to open USB connection: " << result.error().message;
                    return nullptr;
                }
                return std::move(result.value());
            }


            void expectTimeoutError(int errorCode, const char* name, const char* message)
            {
                EXPECT_CALL(*usbmock, error_name(errorCode)).WillOnce(Return(name));
                EXPECT_CALL(*usbmock, strerror(errorCode)).WillOnce(Return(message));
            }


            mock::UsbMock* usbmock{nullptr};
            libusb_device device{};
            libusb_device_handle handle{};
            libusb_device_descriptor descriptor{};
            std::array<libusb_device*, 1> list{&device};
        };


        const InterfaceConfig configuredInterface{2, 0x85, 0x02, std::chrono::milliseconds{750}};
    }


    TEST_F(UsbTransportTest, discoverReturnsDeviceDescriptors)
    {
        expectEnumeration();
        UsbTransport transport;
        const CancellationToken cancellation;

        const auto result = transport.discover(cancellation);
        ASSERT_TRUE(result.isSuccess());
        ASSERT_THAT(result.value(), SizeIs(1));
        EXPECT_THAT(result.value()[0].id, Eq("usb:1ed8:0005:0"));
        EXPECT_THAT(result.value()[0].displayName, HasSubstr("1ed8"));
        EXPECT_THAT(result.value()[0].vendorId, Eq(0x1ed8));
        EXPECT_THAT(result.value()[0].productId, Eq(0x0005));
    }


    TEST_F(UsbTransportTest, discoverMapsLibUsbErrorToStructuredFailure)
    {
        EXPECT_CALL(*usbmock, get_device_list(nullptr, NotNull()))
            .WillOnce(Return(LIBUSB_ERROR_OTHER));
        expectTimeoutError(LIBUSB_ERROR_OTHER, "LIBUSB_ERROR_OTHER", "other failure");
        UsbTransport transport;
        const CancellationToken cancellation;

        const auto result = transport.discover(cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::transport));
        EXPECT_THAT(result.error().message, HasSubstr("other failure"));
    }


    TEST_F(UsbTransportTest, discoverHonoursCancellationBeforeTouchingUsb)
    {
        UsbTransport transport;
        CancellationToken cancellation;
        cancellation.requestCancellation();

        const auto result = transport.discover(cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));
    }


    TEST_F(UsbTransportTest, openUsesConfiguredInterfaceEndpointsAndTimeout)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        const std::array<Byte, 3> writeData{{0x10, 0x11, 0x12}};
        const ByteBuffer readData{0xaa, 0xbb};

        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x85, NotNull(), 2, NotNull(), 750))
            .WillOnce(DoAll(SetArrayArgument<2>(readData.begin(), readData.end()),
                            SetArgPointee<4>(2),
                            Return(LIBUSB_SUCCESS)));
        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x02, NotNull(), 3, NotNull(), 750))
            .WillOnce(DoAll(SetArgPointee<4>(2), Return(LIBUSB_SUCCESS)));

        const CancellationToken cancellation;
        const auto readResult = connection->read(2, cancellation);
        ASSERT_TRUE(readResult.isSuccess());
        EXPECT_THAT(readResult.value(), Eq(readData));

        const auto writeResult = connection->write(writeData, cancellation);
        ASSERT_TRUE(writeResult.isSuccess());
        EXPECT_THAT(writeResult.value(), Eq(2));

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
        EXPECT_FALSE(connection->isOpen());
    }


    TEST_F(UsbTransportTest, openMapsLibUsbOpenErrorToStructuredFailure)
    {
        expectEnumeration();
        EXPECT_CALL(*usbmock, open(&device, NotNull())).WillOnce(Return(LIBUSB_ERROR_ACCESS));
        expectTimeoutError(LIBUSB_ERROR_ACCESS, "LIBUSB_ERROR_ACCESS", "access denied");
        UsbTransport transport;
        const CancellationToken cancellation;

        const auto result = transport.open(deviceInfo(), configuredInterface, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::transport));
        EXPECT_THAT(result.error().message, HasSubstr("access denied"));
    }


    TEST_F(UsbTransportTest, openReportsMissingDeviceAsDisconnected)
    {
        expectEnumeration();
        UsbTransport transport;
        const CancellationToken cancellation;
        const DeviceInfo missing{"usb:1ed8:0005:1", "Missing", 0x1ed8, 0x0005};

        const auto result = transport.open(missing, configuredInterface, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::disconnected));
    }


    TEST_F(UsbTransportTest, readTimeoutIsErrorNotEmptyData)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x85, NotNull(), 64, NotNull(), 750))
            .WillOnce(Return(LIBUSB_ERROR_TIMEOUT));
        expectTimeoutError(LIBUSB_ERROR_TIMEOUT, "LIBUSB_ERROR_TIMEOUT", "transfer timed out");

        const CancellationToken cancellation;
        const auto result = connection->read(64, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::timeout));
        EXPECT_THAT(result.error().message, HasSubstr("timed out"));

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
    }


    TEST_F(UsbTransportTest, readNoDeviceIsDisconnected)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x85, NotNull(), 64, NotNull(), 750))
            .WillOnce(Return(LIBUSB_ERROR_NO_DEVICE));
        expectTimeoutError(LIBUSB_ERROR_NO_DEVICE, "LIBUSB_ERROR_NO_DEVICE", "device removed");

        const CancellationToken cancellation;
        const auto result = connection->read(64, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::disconnected));
        EXPECT_THAT(result.error().message, HasSubstr("device removed"));

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
    }


    TEST_F(UsbTransportTest, writeTransferErrorIsClassified)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        const std::array<Byte, 4> data{{1, 2, 3, 4}};
        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x02, NotNull(), 4, NotNull(), 750))
            .WillOnce(Return(LIBUSB_ERROR_ACCESS));
        expectTimeoutError(LIBUSB_ERROR_ACCESS, "LIBUSB_ERROR_ACCESS", "access denied");

        const CancellationToken cancellation;
        const auto result = connection->write(data, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::transport));

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
    }


    TEST_F(UsbTransportTest, zeroByteReadIsSuccessfulEmptyData)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        EXPECT_CALL(*usbmock, interrupt_transfer(&handle, 0x85, NotNull(), 64, NotNull(), 750))
            .WillOnce(DoAll(SetArgPointee<4>(0), Return(LIBUSB_SUCCESS)));

        const CancellationToken cancellation;
        const auto result = connection->read(64, cancellation);
        ASSERT_TRUE(result.isSuccess());
        EXPECT_THAT(result.value(), IsEmpty());

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
    }


    TEST_F(UsbTransportTest, cancelledReadDoesNotTouchUsb)
    {
        UsbTransport transport;
        auto connection = openConnection(transport, configuredInterface);
        ASSERT_THAT(connection, NotNull());

        CancellationToken cancellation;
        cancellation.requestCancellation();
        const auto result = connection->read(64, cancellation);
        ASSERT_FALSE(result.isSuccess());
        EXPECT_THAT(result.error().kind, Eq(ErrorKind::cancelled));

        expectClose(configuredInterface);
        EXPECT_TRUE(connection->close().isSuccess());
    }
}
