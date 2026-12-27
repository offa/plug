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

#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace plug::core
{
    enum class ErrorKind
    {
        cancelled,
        timeout,
        disconnected,
        transport,
        malformedResponse,
        protocolRejected,
        unsupportedOperation,
        unsupportedDevice,
        internal
    };


    struct Error
    {
        ErrorKind kind{ErrorKind::internal};
        std::string message;
    };


    template <class T>
    class Result
    {
    public:
        static Result success(T value)
        {
            return Result{std::move(value)};
        }

        static Result failure(Error error)
        {
            return Result{std::move(error)};
        }

        [[nodiscard]] bool isSuccess() const noexcept
        {
            return std::holds_alternative<T>(value_);
        }

        explicit operator bool() const noexcept
        {
            return isSuccess();
        }

        [[nodiscard]] T& value()
        {
            if (!isSuccess())
            {
                throw std::logic_error{"Result does not contain a value"};
            }
            return std::get<T>(value_);
        }

        [[nodiscard]] const T& value() const
        {
            if (!isSuccess())
            {
                throw std::logic_error{"Result does not contain a value"};
            }
            return std::get<T>(value_);
        }

        [[nodiscard]] const Error& error() const
        {
            if (isSuccess())
            {
                throw std::logic_error{"Result does not contain an error"};
            }
            return std::get<Error>(value_);
        }

    private:
        explicit Result(T value)
            : value_(std::move(value))
        {
        }

        explicit Result(Error error)
            : value_(std::move(error))
        {
        }

        std::variant<T, Error> value_;
    };


    class Status
    {
    public:
        static Status success()
        {
            return Status{};
        }

        static Status failure(Error error)
        {
            return Status{std::move(error)};
        }

        [[nodiscard]] bool isSuccess() const noexcept
        {
            return !error_.has_value();
        }

        explicit operator bool() const noexcept
        {
            return isSuccess();
        }

        [[nodiscard]] const Error& error() const
        {
            if (isSuccess())
            {
                throw std::logic_error{"Status does not contain an error"};
            }
            return *error_;
        }

    private:
        Status() = default;

        explicit Status(Error error)
            : error_(std::move(error))
        {
        }

        std::optional<Error> error_;
    };
}
