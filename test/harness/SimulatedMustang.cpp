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

#include "harness/SimulatedMustang.h"
#include "SignalChain.h"
#include "com/IdLookup.h"
#include "com/Packet.h"
#include "com/PacketSerializer.h"
#include "mustang/Profiles.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace plug::test::sim
{
    namespace
    {
        using core::ByteBuffer;
        using core::CancellationToken;
        using core::DeviceInfo;
        using core::Error;
        using core::ErrorKind;
        using core::InterfaceConfig;
        using core::Result;
        using core::Status;
        using core::TransportConnection;

        ByteBuffer toBuffer(const com::PacketRawType& packet)
        {
            return ByteBuffer{packet.cbegin(), packet.cend()};
        }

        std::string faultMessage(const SimulatedFault& fault)
        {
            if (!fault.message.empty())
            {
                return fault.message;
            }
            switch (fault.kind)
            {
                case SimulatedFault::Kind::timeout:
                    return "simulated timeout";
                case SimulatedFault::Kind::disconnected:
                    return "simulated disconnect";
                case SimulatedFault::Kind::shortTransfer:
                    return "simulated short transfer";
                case SimulatedFault::Kind::endOfData:
                    return "simulated early end of data";
                case SimulatedFault::Kind::malformedPacket:
                    return "simulated malformed packet";
                case SimulatedFault::Kind::transport:
                default:
                    return "simulated transport error";
            }
        }

        std::array<std::uint8_t, com::packetRawTypeSize> asRaw(const ByteBuffer& bytes)
        {
            std::array<std::uint8_t, com::packetRawTypeSize> raw{};
            const auto count = std::min(raw.size(), bytes.size());
            std::copy_n(bytes.cbegin(), count, raw.begin());
            return raw;
        }

        void updateAmpFromPacket(SimulatedState& state, const ByteBuffer& packet)
        {
            if (packet.size() != com::packetRawTypeSize || packet[1] != 0x03)
            {
                return;
            }

            if (packet[2] == 0x05)
            {
                const auto raw = asRaw(packet);
                const auto payload = com::fromRawData<com::AmpPayload>(raw).getPayload();
                try
                {
                    state.amp.amp_num = lookupAmpById(payload.getModel());
                }
                catch (const std::invalid_argument&)
                {
                }
                try
                {
                    state.amp.cabinet = lookupCabinetById(payload.getCabinet());
                }
                catch (const std::invalid_argument&)
                {
                }
                state.amp.gain = payload.getGain();
                state.amp.volume = payload.getVolume();
                state.amp.treble = payload.getTreble();
                state.amp.middle = payload.getMiddle();
                state.amp.bass = payload.getBass();
                state.amp.noise_gate = payload.getNoiseGate();
                state.amp.master_vol = payload.getMasterVolume();
                state.amp.gain2 = payload.getGain2();
                state.amp.presence = payload.getPresence();
                state.amp.threshold = payload.getThreshold();
                state.amp.depth = payload.getDepth();
                state.amp.bias = payload.getBias();
                state.amp.sag = payload.getSag();
                state.amp.brightness = payload.getBrightness() != 0;
            }
            else if (packet[2] == 0x0d)
            {
                const auto raw = asRaw(packet);
                const auto payload = com::fromRawData<com::AmpPayload>(raw).getPayload();
                state.amp.usb_gain = payload.getUsbGain();
            }
            else if (packet[2] >= 0x06 && packet[2] <= 0x09)
            {
                const auto raw = asRaw(packet);
                const auto payload = com::fromRawData<com::EffectPayload>(raw).getPayload();
                if (payload.getModel() == 0)
                {
                    return;
                }
                const auto slot = payload.getSlot();
                const auto itr = std::find_if(state.effects.begin(), state.effects.end(), [slot](const auto& effect)
                                              { return effect.slot.id() == slot; });
                if (itr == state.effects.end())
                {
                    return;
                }
                try
                {
                    itr->effect_num = lookupEffectById(payload.getModel());
                }
                catch (const std::invalid_argument&)
                {
                    return;
                }
                itr->knob1 = payload.getKnob1();
                itr->knob2 = payload.getKnob2();
                itr->knob3 = payload.getKnob3();
                itr->knob4 = payload.getKnob4();
                itr->knob5 = payload.getKnob5();
                itr->knob6 = payload.getKnob6();
                itr->enabled = true;
            }
        }
    }


    struct SimulatedMustangTransport::Shared
    {
        SimulatedState state;
        std::map<std::size_t, SimulatedFault> readFaults;
        std::map<std::size_t, SimulatedFault> writeFaults;
        std::function<void(TransferKind, std::size_t, const CancellationToken&)> hook;
        std::vector<std::shared_ptr<ConnectionRecord>> connections;
        std::size_t presetPackets{48};
    };


    namespace
    {
        class SimulatedMustangConnection final : public TransportConnection
        {
        public:
            SimulatedMustangConnection(std::shared_ptr<SimulatedMustangTransport::Shared> shared, std::shared_ptr<ConnectionRecord> record)
                : shared_(std::move(shared)), record_(std::move(record))
            {
            }


            Result<std::size_t> write(std::span<const core::Byte> data, const CancellationToken& cancellation) override
            {
                const auto callIndex = record_->writeCalls++;
                if (shared_->hook)
                {
                    shared_->hook(TransferKind::write, callIndex, cancellation);
                }
                if (cancellation.isCancellationRequested())
                {
                    return Result<std::size_t>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
                }
                if (!record_->open)
                {
                    return Result<std::size_t>::failure(Error{ErrorKind::disconnected, "Connection is closed"});
                }

                if (const auto fault = takeFault(shared_->writeFaults, callIndex))
                {
                    if (fault->kind == SimulatedFault::Kind::disconnected)
                    {
                        record_->open = false;
                        return Result<std::size_t>::failure(Error{ErrorKind::disconnected, faultMessage(*fault)});
                    }
                    if (fault->kind == SimulatedFault::Kind::timeout)
                    {
                        return Result<std::size_t>::failure(Error{ErrorKind::timeout, faultMessage(*fault)});
                    }
                    if (fault->kind == SimulatedFault::Kind::shortTransfer)
                    {
                        return Result<std::size_t>::success(std::min(fault->bytes, data.size()));
                    }
                    if (fault->kind == SimulatedFault::Kind::endOfData)
                    {
                        return Result<std::size_t>::success(0);
                    }
                    return Result<std::size_t>::failure(Error{ErrorKind::transport, faultMessage(*fault)});
                }

                ByteBuffer packet{data.begin(), data.end()};
                record_->writtenPackets.push_back(packet);
                updateAmpFromPacket(shared_->state, packet);

                const auto loadCommand = toBuffer(com::serializeLoadCommand().getBytes());
                if (packet == loadCommand)
                {
                    queueLoadResponses();
                }
                else
                {
                    pendingReads_.push_back(ByteBuffer(com::packetRawTypeSize, 0x00));
                }
                return Result<std::size_t>::success(packet.size());
            }


            Result<ByteBuffer> read(std::size_t maxSize, const CancellationToken& cancellation) override
            {
                const auto callIndex = record_->readCalls++;
                if (shared_->hook)
                {
                    shared_->hook(TransferKind::read, callIndex, cancellation);
                }
                if (cancellation.isCancellationRequested())
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
                }
                if (!record_->open)
                {
                    return Result<ByteBuffer>::failure(Error{ErrorKind::disconnected, "Connection is closed"});
                }

                if (const auto fault = takeFault(shared_->readFaults, callIndex))
                {
                    switch (fault->kind)
                    {
                        case SimulatedFault::Kind::timeout:
                            return Result<ByteBuffer>::failure(Error{ErrorKind::timeout, faultMessage(*fault)});
                        case SimulatedFault::Kind::disconnected:
                            record_->open = false;
                            return Result<ByteBuffer>::failure(Error{ErrorKind::disconnected, faultMessage(*fault)});
                        case SimulatedFault::Kind::shortTransfer:
                            return Result<ByteBuffer>::success(ByteBuffer(std::min(fault->bytes, maxSize), 0x00));
                        case SimulatedFault::Kind::endOfData:
                            return Result<ByteBuffer>::success(ByteBuffer{});
                        case SimulatedFault::Kind::malformedPacket:
                        {
                            if (!pendingReads_.empty())
                            {
                                pendingReads_.pop_front();
                            }
                            ByteBuffer packet(com::packetRawTypeSize, 0x00);
                            packet[16 + 2] = 0x09;
                            return Result<ByteBuffer>::success(packet);
                        }
                        case SimulatedFault::Kind::transport:
                        default:
                            return Result<ByteBuffer>::failure(Error{ErrorKind::transport, faultMessage(*fault)});
                    }
                }

                if (pendingReads_.empty())
                {
                    return Result<ByteBuffer>::success(ByteBuffer{});
                }
                auto data = std::move(pendingReads_.front());
                pendingReads_.pop_front();
                if (data.size() > maxSize)
                {
                    data.resize(maxSize);
                }
                return Result<ByteBuffer>::success(std::move(data));
            }


            Status close() override
            {
                if (record_->open)
                {
                    record_->open = false;
                    ++record_->closeCalls;
                }
                pendingReads_.clear();
                return Status::success();
            }


            bool isOpen() const noexcept override
            {
                return record_->open;
            }


        private:
            static std::optional<SimulatedFault> takeFault(std::map<std::size_t, SimulatedFault>& faults, std::size_t callIndex)
            {
                const auto itr = faults.find(callIndex);
                if (itr == faults.end())
                {
                    return std::nullopt;
                }
                auto fault = std::move(itr->second);
                faults.erase(itr);
                return fault;
            }


            void queueLoadResponses()
            {
                pendingReads_.clear();
                for (std::size_t index = 0; index < shared_->presetPackets; ++index)
                {
                    pendingReads_.push_back(ByteBuffer(com::packetRawTypeSize, 0x00));
                }
                const auto& state = shared_->state;
                pendingReads_.push_back(toBuffer(com::serializeName(0, state.presetName).getBytes()));
                pendingReads_.push_back(toBuffer(com::serializeAmpSettings(state.amp).getBytes()));
                for (const auto& effect : state.effects)
                {
                    pendingReads_.push_back(toBuffer(com::serializeEffectSettings(effect).getBytes()));
                }
                pendingReads_.push_back(toBuffer(com::serializeAmpSettingsUsbGain(state.amp).getBytes()));
                pendingReads_.push_back(ByteBuffer{});
            }


            std::shared_ptr<SimulatedMustangTransport::Shared> shared_;
            std::shared_ptr<ConnectionRecord> record_;
            std::deque<ByteBuffer> pendingReads_;
        };
    }


    SimulatedMustangTransport::SimulatedMustangTransport()
        : SimulatedMustangTransport(DeviceInfo{"usb:1ed8:0004:0", "Mustang I/II", 0x1ed8, 0x0004})
    {
    }


    SimulatedMustangTransport::SimulatedMustangTransport(DeviceInfo device)
        : shared_(std::make_shared<Shared>()), device_(std::move(device)), profile_(mustang::matchProfile(device_).value_or(core::DeviceProfile{}))
    {
        if (profile_.presetLimit.has_value())
        {
            shared_->presetPackets = *profile_.presetLimit * 2;
        }
        shared_->state.effects = {
            fx_pedal_settings{FxSlot{0}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{1}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{2}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
            fx_pedal_settings{FxSlot{3}, effects::EMPTY, 0, 0, 0, 0, 0, 0, true},
        };
    }


    void SimulatedMustangTransport::setState(amp_settings amp, std::array<fx_pedal_settings, 4> effects, std::string presetName)
    {
        shared_->state.amp = amp;
        shared_->state.effects = effects;
        shared_->state.presetName = std::move(presetName);
    }


    void SimulatedMustangTransport::setFault(TransferKind kind, std::size_t callIndex, SimulatedFault fault)
    {
        if (kind == TransferKind::read)
        {
            shared_->readFaults[callIndex] = std::move(fault);
        }
        else
        {
            shared_->writeFaults[callIndex] = std::move(fault);
        }
    }


    void SimulatedMustangTransport::clearFaults()
    {
        shared_->readFaults.clear();
        shared_->writeFaults.clear();
    }


    void SimulatedMustangTransport::setTransferHook(std::function<void(TransferKind, std::size_t, const CancellationToken&)> hook)
    {
        shared_->hook = std::move(hook);
    }


    Result<std::vector<DeviceInfo>> SimulatedMustangTransport::discover(const CancellationToken& cancellation)
    {
        if (cancellation.isCancellationRequested())
        {
            return Result<std::vector<DeviceInfo>>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
        }
        return Result<std::vector<DeviceInfo>>::success(std::vector<DeviceInfo>{device_});
    }


    Result<std::unique_ptr<TransportConnection>> SimulatedMustangTransport::open(const DeviceInfo& device, const InterfaceConfig& configuration, const CancellationToken& cancellation)
    {
        if (cancellation.isCancellationRequested())
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::cancelled, "Operation cancelled"});
        }
        if (device.vendorId != device_.vendorId || device.productId != device_.productId)
        {
            return Result<std::unique_ptr<TransportConnection>>::failure(Error{ErrorKind::disconnected, "Simulated device not found"});
        }

        auto record = std::make_shared<ConnectionRecord>();
        record->configuration = configuration;
        shared_->connections.push_back(record);
        std::unique_ptr<TransportConnection> connection = std::make_unique<SimulatedMustangConnection>(shared_, record);
        return Result<std::unique_ptr<TransportConnection>>::success(std::move(connection));
    }


    const DeviceInfo& SimulatedMustangTransport::device() const noexcept
    {
        return device_;
    }


    const core::DeviceProfile& SimulatedMustangTransport::profile() const noexcept
    {
        return profile_;
    }


    const SimulatedState& SimulatedMustangTransport::state() const noexcept
    {
        return shared_->state;
    }


    const std::vector<std::shared_ptr<ConnectionRecord>>&
    SimulatedMustangTransport::connections() const noexcept
    {
        return shared_->connections;
    }
}
