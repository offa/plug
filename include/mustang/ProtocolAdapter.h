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

#include "core/Profile.h"
#include "core/Protocol.h"
#include "core/Transport.h"
#include <memory>
#include <optional>
#include <string_view>

namespace plug::mustang
{
    namespace diagnostics
    {
        inline constexpr std::string_view unknownAmpId{"unknown-amp-id"};
        inline constexpr std::string_view unknownCabinetId{"unknown-cabinet-id"};
        inline constexpr std::string_view unknownEffectId{"unknown-effect-id"};
    }


    class MustangProtocolFamily final : public core::ProtocolFamily
    {
    public:
        [[nodiscard]] std::optional<core::DeviceProfile> matchProfile(const core::DeviceInfo& device) const override;
        core::Result<std::unique_ptr<core::ProtocolSession>> openSession(const core::DeviceInfo& device, const core::DeviceProfile& profile, core::TransportConnection& transport, const core::CancellationToken& cancellation, const core::ProgressCallback& progress) override;
    };
}
