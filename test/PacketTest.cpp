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

#include "com/Packet.h"
#include <gmock/gmock.h>

namespace plug::test
{
    using namespace testing;
    using namespace plug::com;

    constexpr std::size_t sizePayload{48};

    TEST(PacketTest, packetFormat)
    {
        Header h{};
        h.setDSP(DSP::opSave);
        EffectPayload pl{};
        pl.setKnob3(3);

        const Packet<EffectPayload> p{h, pl};
        Packet<EffectPayload> p2{};
        p2.setHeader(h);
        p2.setPayload(pl);


        EXPECT_THAT(p.getHeader().getBytes(), ContainerEq(h.getBytes()));
        EXPECT_THAT(p.getPayload().getBytes(), ContainerEq(pl.getBytes()));
        EXPECT_THAT(p2.getHeader().getBytes(), ContainerEq(h.getBytes()));
        EXPECT_THAT(p2.getPayload().getBytes(), ContainerEq(pl.getBytes()));
    }

    TEST(PacketTest, packetFromData)
    {
        Header h{};
        h.setDSP(DSP::opSaveEffectName);
        const auto headerBytes = h.getBytes();

        const std::string name = "abcdefg";
        NamePayload pl{};
        pl.setName(name);
        const auto payloadBytes = pl.getBytes();

        std::array<std::uint8_t, 64> data{{}};
        auto itr = std::copy(headerBytes.cbegin(), headerBytes.cend(), data.begin());
        std::copy(payloadBytes.cbegin(), payloadBytes.cend(), itr);

        Packet<NamePayload> p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getHeader().getDSP(), DSP::opSaveEffectName);
        EXPECT_EQ(p.getPayload().getName(), name);
    }

    TEST(PacketTest, packetBytes)
    {
        Header h{};
        h.setDSP(DSP::effect0);
        EffectPayload pl{};
        pl.setKnob2(7);
        const auto headerBytes = h.getBytes();
        const auto payloadBytes = pl.getBytes();

        const Packet<EffectPayload> p{h, pl};
        std::array<std::uint8_t, 64> expected{{}};
        const auto itr = std::copy(headerBytes.cbegin(), headerBytes.cend(), expected.begin());
        std::copy(payloadBytes.cbegin(), payloadBytes.cend(), itr);

        EXPECT_THAT(p.getBytes(), ContainerEq(expected));
    }

    TEST(PacketTest, headerFixedFields)
    {
        Header h{};
        const auto bytes = h.getBytes();
        EXPECT_EQ(bytes[3], 0x00);
        EXPECT_EQ(bytes[5], 0x00);
        EXPECT_EQ(bytes[8], 0x00);
        EXPECT_EQ(bytes[9], 0x00);
        EXPECT_EQ(bytes[10], 0x00);
        EXPECT_EQ(bytes[11], 0x00);
        EXPECT_EQ(bytes[12], 0x00);
        EXPECT_EQ(bytes[13], 0x00);
        EXPECT_EQ(bytes[14], 0x00);
        EXPECT_EQ(bytes[15], 0x00);
    }

    TEST(PacketTest, headerUnknownSpecificFields)
    {
        Header h{};
        EXPECT_EQ(h.getBytes()[3], 0x00);
        EXPECT_EQ(h.getBytes()[6], 0x00);
        EXPECT_EQ(h.getBytes()[7], 0x00);
        h.setUnknown(0x02, 0x01, 0x03);
        EXPECT_EQ(h.getBytes()[3], 0x02);
        EXPECT_EQ(h.getBytes()[6], 0x01);
        EXPECT_EQ(h.getBytes()[7], 0x03);
    }

    TEST(PacketTest, headerStage)
    {
        Header h{};
        h.setStage(Stage::init0);
        EXPECT_EQ(h.getBytes()[0], 0x00);
        h.setStage(Stage::init1);
        EXPECT_EQ(h.getBytes()[0], 0x1a);
        h.setStage(Stage::ready);
        EXPECT_EQ(h.getBytes()[0], 0x1c);
        h.setStage(Stage::unknown);
        EXPECT_EQ(h.getBytes()[0], 0xff);
    }

    TEST(PacketTest, headerType)
    {
        Header h{};
        h.setType(Type::operation);
        EXPECT_EQ(h.getBytes()[1], 0x01);
        h.setType(Type::data);
        EXPECT_EQ(h.getBytes()[1], 0x03);
        h.setType(Type::init0);
        EXPECT_EQ(h.getBytes()[1], 0xc3);
        h.setType(Type::init1);
        EXPECT_EQ(h.getBytes()[1], 0xc1);
        h.setType(Type::load);
        EXPECT_EQ(h.getBytes()[1], 0xc1);
    }

    TEST(PacketTest, headerDsp)
    {
        Header h{};
        h.setDSP(DSP::none);
        EXPECT_EQ(h.getBytes()[2], 0x00);
        h.setDSP(DSP::amp);
        EXPECT_EQ(h.getBytes()[2], 0x05);
        h.setDSP(DSP::usbGain);
        EXPECT_EQ(h.getBytes()[2], 0x0d);
        h.setDSP(DSP::effect0);
        EXPECT_EQ(h.getBytes()[2], 0x06);
        h.setDSP(DSP::effect1);
        EXPECT_EQ(h.getBytes()[2], 0x07);
        h.setDSP(DSP::effect2);
        EXPECT_EQ(h.getBytes()[2], 0x08);
        h.setDSP(DSP::effect3);
        EXPECT_EQ(h.getBytes()[2], 0x09);
        h.setDSP(DSP::opSave);
        EXPECT_EQ(h.getBytes()[2], 0x03);
        h.setDSP(DSP::opSaveEffectName);
        EXPECT_EQ(h.getBytes()[2], 0x04);
        h.setDSP(DSP::opSelectMemBank);
        EXPECT_EQ(h.getBytes()[2], 0x01);
    }

    TEST(PacketTest, headerSlot)
    {
        Header h{};
        h.setSlot(10);
        EXPECT_EQ(h.getBytes()[4], 10);
    }

    TEST(PacketTest, headerFromData)
    {
        std::array<std::uint8_t, 16> data{{}};
        data[0] = 0x1a;
        data[1] = 0x03;
        data[2] = 0x09;
        data[4] = 0xab;

        Header header{};
        header.fromBytes(data);
        EXPECT_EQ(header.getStage(), Stage::init1);
        EXPECT_EQ(header.getType(), Type::data);
        EXPECT_EQ(header.getDSP(), DSP::effect3);
        EXPECT_EQ(header.getSlot(), 0xab);
    }

    TEST(PacketTest, headerStageFromData)
    {
        std::array<std::uint8_t, 16> data{{}};
        Header header{};

        data[0] = 0x00;
        header.fromBytes(data);
        EXPECT_EQ(header.getStage(), Stage::init0);
        data[0] = 0x1a;
        header.fromBytes(data);
        EXPECT_EQ(header.getStage(), Stage::init1);
        data[0] = 0x1c;
        header.fromBytes(data);
        EXPECT_EQ(header.getStage(), Stage::ready);
        data[0] = 0x93;
        header.fromBytes(data);
        EXPECT_EQ(header.getStage(), Stage::unknown);
    }

    TEST(PacketTest, headerTypeFromData)
    {
        std::array<std::uint8_t, 16> data{{}};
        Header header{};

        data[1] = 0x01;
        header.fromBytes(data);
        EXPECT_EQ(header.getType(), Type::operation);
        data[1] = 0x03;
        header.fromBytes(data);
        EXPECT_EQ(header.getType(), Type::data);
        data[1] = 0xc3;
        header.fromBytes(data);
        EXPECT_EQ(header.getType(), Type::init0);
        data[1] = 0xc1;
        header.fromBytes(data);
        EXPECT_EQ(header.getType(), Type::load);
    }

    TEST(PacketTest, headerTypeFromDataThrowsOnInvalidValue)
    {
        std::array<std::uint8_t, 16> data{{}};
        Header header{};

        data[1] = 0x99;
        header.fromBytes(data);
        EXPECT_THROW(header.getType(), std::domain_error);
    }

    TEST(PacketTest, headerDSPFromData)
    {
        std::array<std::uint8_t, 16> data{{}};
        Header header{};

        data[2] = 0x00;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::none);
        data[2] = 0x05;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::amp);
        data[2] = 0x0d;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::usbGain);
        data[2] = 0x06;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::effect0);
        data[2] = 0x07;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::effect1);
        data[2] = 0x08;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::effect2);
        data[2] = 0x09;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::effect3);
        data[2] = 0x03;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::opSave);
        data[2] = 0x04;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::opSaveEffectName);
        data[2] = 0x01;
        header.fromBytes(data);
        EXPECT_EQ(header.getDSP(), DSP::opSelectMemBank);
    }

    TEST(PacketTest, headerDSPFromDataThrowsOnInvalidValue)
    {
        std::array<std::uint8_t, 16> data{{}};
        Header header{};

        data[2] = 0x99;
        header.fromBytes(data);
        EXPECT_THROW(header.getDSP(), std::domain_error);
    }

    TEST(PacketTest, headerSlotFromData)
    {
        std::array<std::uint8_t, 16> data{{}};
        data[4] = 0x17;

        Header header{};
        header.fromBytes(data);
        EXPECT_EQ(header.getSlot(), 0x17);
    }

    TEST(PacketTest, emptyPayload)
    {
        EmptyPayload p{};
        EXPECT_THAT(p.getBytes(), Each(0x00));
    }

    TEST(PacketTest, namePayload)
    {
        const std::string name = "abc def ghi 123";
        std::array<std::uint8_t, sizePayload> expected{{}};
        expected.fill(0x00);
        std::copy(name.cbegin(), name.cend(), expected.begin());

        NamePayload p{};
        p.setName(name);

        EXPECT_THAT(p.getBytes(), ContainerEq(expected));
    }

    TEST(PacketTest, namePayloadFixedFields)
    {
        NamePayload p{};
        const auto bytes = p.getBytes();
        std::array<std::uint8_t, 16> actual{{}};
        std::copy_n(std::next(bytes.cbegin(), 32), 16, actual.begin());

        EXPECT_THAT(actual, Each(0x00));
    }

    TEST(PacketTest, namePayloadHasLimitedNameLength)
    {
        const std::string name = "aaaaaaaaaabbbbbbbbbbccccccccccdddddddddd";
        std::array<std::uint8_t, sizePayload> expected{{}};
        expected.fill(0x00);
        std::copy_n(name.cbegin(), 32, expected.begin());

        NamePayload p{};
        p.setName(name);

        EXPECT_THAT(p.getBytes(), ContainerEq(expected));
    }

    TEST(PacketTest, namePayloadFromData)
    {
        const std::string name = "abc 123";
        std::array<std::uint8_t, sizePayload> data{{}};
        data.fill(0x00);
        std::copy(name.cbegin(), name.cend(), data.begin());

        NamePayload p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getName(), name);
    }

    TEST(PacketTest, namePayloadFromDataLimitsLength)
    {
        const std::string name = "00000000001111111111222222222233xxxxxxxx";
        std::array<std::uint8_t, sizePayload> data{{}};
        data.fill(0x00);
        std::copy(name.cbegin(), name.cend(), data.begin());

        NamePayload p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getName().size(), 32u);
        EXPECT_EQ(p.getName(), "00000000001111111111222222222233");
    }

    TEST(PacketTest, effectPayloadKnobs)
    {
        EffectPayload p{};
        p.setKnob1(11);
        p.setKnob2(12);
        p.setKnob3(13);
        p.setKnob4(14);
        p.setKnob5(15);
        p.setKnob6(16);

        EXPECT_EQ(p.getBytes()[16], 11);
        EXPECT_EQ(p.getBytes()[17], 12);
        EXPECT_EQ(p.getBytes()[18], 13);
        EXPECT_EQ(p.getBytes()[19], 14);
        EXPECT_EQ(p.getBytes()[20], 15);
        EXPECT_EQ(p.getBytes()[21], 16);
    }

    TEST(PacketTest, effectPayloadSlot)
    {
        EffectPayload p{};
        p.setSlot(3);

        EXPECT_EQ(p.getBytes()[2], 3);
    }

    TEST(PacketTest, effectPayloadModel)
    {
        EffectPayload p{};
        p.setModel(17);

        EXPECT_EQ(p.getBytes()[0], 17);
    }

    TEST(PacketTest, effectPayloadModel16bit)
    {
        EffectPayload p{};
        p.setModel(0x101f);

        EXPECT_EQ(p.getBytes()[0], 0x1f);
        EXPECT_EQ(p.getBytes()[1], 0x10);
    }

    TEST(PacketTest, effectPayloadFixedFields)
    {
        constexpr std::uint8_t unknown{0x00};
        std::array<std::uint8_t, 48> expected{{}};
        expected.fill(0x00);
        expected[1] = 0x00;
        expected[3] = unknown;
        expected[4] = unknown;
        expected[5] = unknown;

        EffectPayload p{};
        const auto bytes = p.getBytes();
        std::array<std::uint8_t, 10> empty0{{}};
        std::copy_n(std::next(bytes.cbegin(), 6), 10, empty0.begin());
        std::array<std::uint8_t, 10> empty1{{}};
        std::copy_n(std::next(bytes.cbegin(), 22), 10, empty1.begin());
        std::array<std::uint8_t, 16> empty2{{}};
        std::copy_n(std::next(bytes.cbegin(), 32), 16, empty2.begin());

        EXPECT_EQ(bytes[1], 0x00);
        EXPECT_EQ(bytes[3], unknown);
        EXPECT_EQ(bytes[4], unknown);
        EXPECT_EQ(bytes[5], unknown);
        EXPECT_THAT(empty0, Each(0x00));
        EXPECT_THAT(empty1, Each(0x00));
        EXPECT_THAT(empty2, Each(0x00));
    }

    TEST(PacketTest, effectPayloadUnknownSpecificFields)
    {
        EffectPayload p{};
        p.setUnknown(0x11, 0x22, 0x33);

        EXPECT_EQ(p.getBytes()[3], 0x11);
        EXPECT_EQ(p.getBytes()[4], 0x22);
        EXPECT_EQ(p.getBytes()[5], 0x33);
    }

    TEST(PacketTest, effectPayloadFromData)
    {
        std::array<std::uint8_t, 48> data{{}};
        data[0] = 8;
        data[2] = 3;
        data[16] = 11;
        data[17] = 12;
        data[18] = 13;
        data[19] = 14;
        data[20] = 15;
        data[21] = 16;

        EffectPayload p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getModel(), 8);
        EXPECT_EQ(p.getSlot(), 3);
        EXPECT_EQ(p.getKnob1(), 11);
        EXPECT_EQ(p.getKnob2(), 12);
        EXPECT_EQ(p.getKnob3(), 13);
        EXPECT_EQ(p.getKnob4(), 14);
        EXPECT_EQ(p.getKnob5(), 15);
        EXPECT_EQ(p.getKnob6(), 16);
    }

    TEST(PacketTest, ampPayloadSettings)
    {
        AmpPayload p{};
        p.setModel(0xab);
        p.setVolume(0xaa);
        p.setGain(0x11);
        p.setGain2(0x22);
        p.setMasterVolume(0x03);
        p.setTreble(0x1a);
        p.setMiddle(0x1b);
        p.setBass(0x1c);
        p.setPresence(0x1d);
        p.setDepth(0x21);
        p.setBias(0x12);
        p.setNoiseGate(0x05);
        p.setCabinet(0x06);
        p.setThreshold(0x07);
        p.setSag(0x08);
        p.setBrightness(0x09);

        EXPECT_EQ(p.getBytes()[0], 0xab);
        EXPECT_EQ(p.getBytes()[16], 0xaa);
        EXPECT_EQ(p.getBytes()[17], 0x11);
        EXPECT_EQ(p.getBytes()[18], 0x22);
        EXPECT_EQ(p.getBytes()[19], 0x03);
        EXPECT_EQ(p.getBytes()[20], 0x1a);
        EXPECT_EQ(p.getBytes()[21], 0x1b);
        EXPECT_EQ(p.getBytes()[22], 0x1c);
        EXPECT_EQ(p.getBytes()[23], 0x1d);
        EXPECT_EQ(p.getBytes()[25], 0x21);
        EXPECT_EQ(p.getBytes()[26], 0x12);
        EXPECT_EQ(p.getBytes()[31], 0x05);
        EXPECT_EQ(p.getBytes()[32], 0x07);
        EXPECT_EQ(p.getBytes()[33], 0x06);
        EXPECT_EQ(p.getBytes()[35], 0x08);
        EXPECT_EQ(p.getBytes()[36], 0x09);
    }

    TEST(PacketTest, ampPayloadUsbSettings)
    {
        AmpPayload p{};
        p.setUsbGain(0x12);

        EXPECT_EQ(p.getBytes()[0], 0x12);
    }

    TEST(PacketTest, ampPayloadFixedFields)
    {
        constexpr std::uint8_t unknown{0x00};
        AmpPayload p{};
        const auto bytes = p.getBytes();
        std::array<std::uint8_t, 15> empty0{{}};
        std::copy_n(std::next(bytes.cbegin(), 1), 15, empty0.begin());
        std::array<std::uint8_t, 9> empty1{{}};
        std::copy_n(std::next(bytes.cbegin(), 39), 9, empty1.begin());

        EXPECT_EQ(bytes[24], unknown);
        EXPECT_EQ(bytes[27], unknown);
        EXPECT_EQ(bytes[28], unknown);
        EXPECT_EQ(bytes[29], unknown);
        EXPECT_EQ(bytes[30], unknown);
        EXPECT_EQ(bytes[34], unknown);
        EXPECT_EQ(bytes[38], unknown);
        EXPECT_THAT(empty0, Each(0x00));
        EXPECT_THAT(empty1, Each(0x00));
    }

    TEST(PacketTest, ampPayloadUnknownSpecificFields)
    {
        AmpPayload p{};
        p.setUnknown(0x01, 0x02, 0x03);
        p.setUnknownAmpSpecific(0x21, 0x22, 0x23, 0x24, 0x25);

        EXPECT_EQ(p.getBytes()[24], 0x01);
        EXPECT_EQ(p.getBytes()[27], 0x02);
        EXPECT_EQ(p.getBytes()[37], 0x03);

        EXPECT_EQ(p.getBytes()[28], 0x21);
        EXPECT_EQ(p.getBytes()[29], 0x22);
        EXPECT_EQ(p.getBytes()[30], 0x23);
        EXPECT_EQ(p.getBytes()[34], 0x24);
        EXPECT_EQ(p.getBytes()[38], 0x25);
    }

    TEST(PacketTest, ampPayloadFromData)
    {
        std::array<std::uint8_t, sizePayload> data{{}};
        data[0] = 0xab;
        data[16] = 0xaa;
        data[17] = 0x11;
        data[18] = 0x22;
        data[19] = 0x03;
        data[20] = 0x1a;
        data[21] = 0x1b;
        data[22] = 0x1c;
        data[23] = 0x1d;
        data[25] = 0x21;
        data[26] = 0x12;
        data[31] = 0x05;
        data[32] = 0x07;
        data[33] = 0x06;
        data[35] = 0x08;
        data[36] = 0x09;

        AmpPayload p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getModel(), 0xab);
        EXPECT_EQ(p.getVolume(), 0xaa);
        EXPECT_EQ(p.getGain(), 0x11);
        EXPECT_EQ(p.getGain2(), 0x22);
        EXPECT_EQ(p.getMasterVolume(), 0x03);
        EXPECT_EQ(p.getTreble(), 0x1a);
        EXPECT_EQ(p.getMiddle(), 0x1b);
        EXPECT_EQ(p.getBass(), 0x1c);
        EXPECT_EQ(p.getPresence(), 0x1d);
        EXPECT_EQ(p.getDepth(), 0x21);
        EXPECT_EQ(p.getBias(), 0x12);
        EXPECT_EQ(p.getNoiseGate(), 0x05);
        EXPECT_EQ(p.getCabinet(), 0x06);
        EXPECT_EQ(p.getThreshold(), 0x07);
        EXPECT_EQ(p.getSag(), 0x08);
        EXPECT_EQ(p.getBrightness(), 0x09);
    }


    TEST(PacketTest, ampPayloadUsbGainFromData)
    {
        std::array<std::uint8_t, sizePayload> data{{}};
        data[0] = 0x12;

        AmpPayload p{};
        p.fromBytes(data);

        EXPECT_EQ(p.getUsbGain(), 0x12);
    }
}
