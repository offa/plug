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

#include "core/Progress.h"

namespace plug::core
{
    CancellationToken::CancellationToken()
        : cancelled_(std::make_shared<std::atomic_bool>(false))
    {
    }


    void CancellationToken::requestCancellation() const noexcept
    {
        cancelled_->store(true, std::memory_order_relaxed);
    }


    bool CancellationToken::isCancellationRequested() const noexcept
    {
        return cancelled_->load(std::memory_order_relaxed);
    }
}
