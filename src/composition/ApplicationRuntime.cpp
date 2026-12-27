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

#include "composition/ApplicationRuntime.h"
#include "app/Executor.h"
#include "com/UsbTransport.h"
#include "mustang/ProtocolAdapter.h"
#include <utility>
#include <vector>

namespace plug::composition
{
    struct ApplicationRuntime::Impl
    {
        explicit Impl(app::ApplicationListener listener)
            : session(executor, transport, std::vector<core::ProtocolFamily*>{&mustangFamily}, std::move(listener))
        {
        }

        app::WorkerExecutor executor;
        com::UsbTransport transport;
        mustang::MustangProtocolFamily mustangFamily;
        app::ApplicationSession session;
    };


    ApplicationRuntime::ApplicationRuntime(app::ApplicationListener listener)
        : impl_(std::make_unique<Impl>(std::move(listener)))
    {
    }


    ApplicationRuntime::~ApplicationRuntime() = default;


    app::ApplicationSession& ApplicationRuntime::session() noexcept
    {
        return impl_->session;
    }


    const app::ApplicationSession& ApplicationRuntime::session() const noexcept
    {
        return impl_->session;
    }
}
