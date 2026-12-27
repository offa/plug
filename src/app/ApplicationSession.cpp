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

#include "app/ApplicationSession.h"
#include <algorithm>
#include <mutex>
#include <string>
#include <utility>

namespace plug::app
{
    namespace
    {
        using core::ControlChange;
        using core::DeviceInfo;
        using core::DeviceProfile;
        using core::DeviceState;
        using core::Error;
        using core::ErrorKind;
        using core::ProgressCallback;
        using core::ProgressUpdate;
        using core::ProtocolFamily;
        using core::ProtocolSession;
        using core::Status;
        using core::TransportConnection;

        void closeResources(std::unique_ptr<ProtocolSession> protocol, std::unique_ptr<TransportConnection> transport)
        {
            if (protocol)
            {
                static_cast<void>(protocol->close());
            }
            if (transport && transport->isOpen())
            {
                static_cast<void>(transport->close());
            }
        }
    }


    struct ApplicationSession::Impl
    {
        struct ActiveSession
        {
            SessionId session{0};
            std::unique_ptr<ProtocolSession> protocol;
            std::unique_ptr<TransportConnection> transport;
            DeviceProfile profile;
            core::CancellationToken token;
        };


        struct PendingEdit
        {
            ControlChange change;
            std::uint64_t revision{0};
        };


        Impl(Executor& executorReference, core::Transport& transportReference, std::vector<ProtocolFamily*> familiesReference, ApplicationListener listenerValue)
            : executor(executorReference), transport(transportReference), families(std::move(familiesReference)), listener(std::move(listenerValue))
        {
        }


        SessionId beginConnectLocked(DeviceInfo device)
        {
            currentToken.requestCancellation();
            const auto session = ++nextSessionId;
            currentGeneration = session;
            currentToken = core::CancellationToken{};
            snapshot = SessionSnapshot{};
            snapshot.session = session;
            snapshot.state = ConnectionState::connecting;
            if (!device.id.empty())
            {
                snapshot.device = std::move(device);
            }
            pending.clear();
            applyScheduled = false;
            return session;
        }


        void connect(DeviceInfo device)
        {
            auto requested = device;
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                session = beginConnectLocked(std::move(device));
            }

            emitSnapshot();
            executor.post([this, session, device = std::move(requested)]() mutable
                          { doConnect(session, std::move(device)); });
        }


        void connectFirstAvailable()
        {
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                session = beginConnectLocked(DeviceInfo{});
            }

            emitSnapshot();
            executor.post([this, session]
                          { doDiscoverAndConnect(session); });
        }


        void setListener(ApplicationListener value)
        {
            std::lock_guard lock{mutex};
            listener = std::move(value);
        }


        void doDiscoverAndConnect(SessionId session)
        {
            core::CancellationToken token;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    return;
                }
                token = currentToken;
            }

            emitProgress(session, ProgressUpdate{core::ProgressPhase::connecting, "discovering devices"});
            auto discovered = transport.discover(token);
            if (!isCurrent(session))
            {
                return;
            }
            if (!discovered)
            {
                publishFailure(session, OperationKind::connect, discovered.error());
                return;
            }

            const DeviceInfo* selected = nullptr;
            for (const auto& device : discovered.value())
            {
                const auto matched = std::any_of(families.cbegin(), families.cend(), [&device](auto* family)
                                                 { return family != nullptr && family->matchProfile(device).has_value(); });
                if (matched)
                {
                    selected = &device;
                    break;
                }
            }

            if (selected == nullptr)
            {
                publishFailure(session, OperationKind::connect, Error{ErrorKind::unsupportedDevice, "No supported device found"});
                return;
            }

            doConnect(session, *selected);
        }


        void disconnect()
        {
            SessionId previousSession = 0;
            {
                std::lock_guard lock{mutex};
                previousSession = snapshot.session;
                currentToken.requestCancellation();
                currentGeneration = 0;
                snapshot.session = 0;
                snapshot.state = ConnectionState::disconnecting;
                snapshot.lastError.reset();
                applyScheduled = false;
            }

            emitSnapshot();
            if (previousSession != 0)
            {
                emitProgress(previousSession, ProgressUpdate{core::ProgressPhase::disconnecting, "closing"});
            }
            executor.post([this, previousSession]
                          { doDisconnect(previousSession); });
        }


        void submitControlChanges(std::vector<ControlChange> changes)
        {
            bool schedule = false;
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                for (auto& change : changes)
                {
                    storePendingLocked(std::move(change));
                }
                refreshSnapshotPendingLocked();

                if (currentGeneration != 0 && active.has_value() && canAutoApplyLocked() && !applyScheduled)
                {
                    applyScheduled = true;
                    schedule = true;
                    session = currentGeneration;
                }
            }

            emitSnapshot();
            if (schedule)
            {
                executor.post([this, session]
                              { doApply(session); });
            }
        }


        void cancelPendingChanges()
        {
            bool hadScheduledApply = false;
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                hadScheduledApply = applyScheduled;
                session = currentGeneration;
                applyScheduled = false;
                pending.clear();
                refreshSnapshotPendingLocked();
            }

            emitSnapshot();
            if (hadScheduledApply && session != 0)
            {
                emitOperation(session, OperationKind::apply, Status::failure(Error{ErrorKind::cancelled, "Pending apply cancelled"}));
            }
        }


        void retryPendingChanges()
        {
            bool schedule = false;
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != 0 && active.has_value() && !pending.empty() && !applyScheduled)
                {
                    applyScheduled = true;
                    schedule = true;
                    session = currentGeneration;
                }
            }

            if (schedule)
            {
                executor.post([this, session]
                              { doApply(session); });
            }
        }


        void reload()
        {
            bool schedule = false;
            SessionId session = 0;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != 0 && active.has_value())
                {
                    pending.clear();
                    applyScheduled = false;
                    refreshSnapshotPendingLocked();
                    snapshot.state = ConnectionState::loading;
                    snapshot.lastError.reset();
                    session = currentGeneration;
                    schedule = true;
                }
            }

            if (schedule)
            {
                emitSnapshot();
                executor.post([this, session]
                              { doReload(session); });
            }
        }


        [[nodiscard]] SessionSnapshot currentSnapshot() const
        {
            std::lock_guard lock{mutex};
            return snapshot;
        }


        void doConnect(SessionId session, DeviceInfo device)
        {
            std::unique_ptr<ProtocolSession> oldProtocol;
            std::unique_ptr<TransportConnection> oldTransport;
            core::CancellationToken token;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    return;
                }
                if (active.has_value())
                {
                    oldProtocol = std::move(active->protocol);
                    oldTransport = std::move(active->transport);
                    active.reset();
                }
                token = currentToken;
            }
            closeResources(std::move(oldProtocol), std::move(oldTransport));

            ProtocolFamily* family = nullptr;
            std::optional<DeviceProfile> profile;
            for (auto* candidate : families)
            {
                if (candidate == nullptr)
                {
                    continue;
                }
                auto matched = candidate->matchProfile(device);
                if (matched.has_value())
                {
                    family = candidate;
                    profile = std::move(matched);
                    break;
                }
            }

            if (family == nullptr || !profile.has_value())
            {
                publishFailure(session, OperationKind::connect, Error{ErrorKind::unsupportedDevice, "Unsupported device: " + device.displayName});
                return;
            }

            if (!isCurrent(session))
            {
                return;
            }
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    return;
                }
                snapshot.device = device;
                snapshot.profile = *profile;
            }

            emitProgress(session, ProgressUpdate{core::ProgressPhase::connecting, "opening transport"});
            auto connectionResult = transport.open(device, profile->interfaceConfig.value_or(core::InterfaceConfig{}), token);
            if (!connectionResult)
            {
                publishFailure(session, OperationKind::connect, connectionResult.error());
                return;
            }
            auto connection = std::move(connectionResult.value());
            if (!isCurrent(session))
            {
                closeResources(std::unique_ptr<ProtocolSession>{}, std::move(connection));
                return;
            }

            emitProgress(session, ProgressUpdate{core::ProgressPhase::connecting, "opening session"});
            auto protocolResult = family->openSession(device, *profile, *connection, token, progressCallback(session));
            if (!protocolResult)
            {
                closeResources(std::unique_ptr<ProtocolSession>{}, std::move(connection));
                publishFailure(session, OperationKind::connect, protocolResult.error());
                return;
            }
            auto protocol = std::move(protocolResult.value());
            if (!isCurrent(session))
            {
                closeResources(std::move(protocol), std::move(connection));
                return;
            }

            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    // Will be closed below after releasing the lock.
                }
                else
                {
                    snapshot.profile = *profile;
                    snapshot.state = ConnectionState::loading;
                    snapshot.lastError.reset();
                }
            }
            if (!isCurrent(session))
            {
                closeResources(std::move(protocol), std::move(connection));
                return;
            }
            emitSnapshot();

            auto stateResult = protocol->readState(token, progressCallback(session));
            if (!isCurrent(session))
            {
                closeResources(std::move(protocol), std::move(connection));
                return;
            }
            if (!stateResult)
            {
                closeResources(std::move(protocol), std::move(connection));
                publishFailure(session, OperationKind::connect, stateResult.error());
                return;
            }

            bool stale = false;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    stale = true;
                }
                else
                {
                    active = ActiveSession{session, std::move(protocol), std::move(connection), *profile, token};
                    snapshot.profile = *profile;
                    snapshot.deviceState = std::move(stateResult.value());
                    snapshot.state = ConnectionState::ready;
                    snapshot.lastError.reset();
                    refreshSnapshotPendingLocked();
                }
            }
            if (stale)
            {
                closeResources(std::move(protocol), std::move(connection));
                return;
            }

            emitSnapshot();
            emitOperation(session, OperationKind::connect, Status::success());
            schedulePendingApplyIfNeeded(session);
        }


        void doDisconnect(SessionId previousSession)
        {
            std::unique_ptr<ProtocolSession> protocol;
            std::unique_ptr<TransportConnection> transportConnection;
            {
                std::lock_guard lock{mutex};
                if (active.has_value())
                {
                    protocol = std::move(active->protocol);
                    transportConnection = std::move(active->transport);
                    active.reset();
                }
            }

            Status closeStatus = Status::success();
            if (protocol)
            {
                closeStatus = protocol->close();
            }
            if (transportConnection && transportConnection->isOpen())
            {
                const auto transportStatus = transportConnection->close();
                if (closeStatus.isSuccess() && !transportStatus.isSuccess())
                {
                    closeStatus = transportStatus;
                }
            }

            bool publish = false;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration == 0)
                {
                    snapshot.session = 0;
                    snapshot.state = ConnectionState::disconnected;
                    snapshot.lastError.reset();
                    if (!closeStatus.isSuccess())
                    {
                        snapshot.lastError = closeStatus.error();
                    }
                    refreshSnapshotPendingLocked();
                    publish = true;
                }
            }

            if (publish)
            {
                emitSnapshot();
                emitOperation(previousSession, OperationKind::disconnect, closeStatus);
            }
        }


        void doApply(SessionId session)
        {
            std::vector<PendingEdit> batch;
            core::CancellationToken token;
            ProtocolSession* protocol = nullptr;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session || !active.has_value())
                {
                    return;
                }
                applyScheduled = false;
                if (pending.empty())
                {
                    return;
                }
                batch = pending;
                token = active->token;
                protocol = active->protocol.get();
                snapshot.state = ConnectionState::applying;
                snapshot.lastError.reset();
                refreshSnapshotPendingLocked();
            }
            emitSnapshot();

            std::vector<ControlChange> changes;
            changes.reserve(batch.size());
            for (const auto& edit : batch)
            {
                changes.push_back(edit.change);
            }
            const auto status = protocol->applyChanges(changes, token, progressCallback(session));

            if (!isCurrent(session))
            {
                return;
            }

            if (status.isSuccess())
            {
                bool scheduleNext = false;
                {
                    std::lock_guard lock{mutex};
                    if (currentGeneration != session || !active.has_value())
                    {
                        return;
                    }
                    if (snapshot.deviceState.has_value())
                    {
                        for (const auto& edit : batch)
                        {
                            static_cast<void>(core::setControlValue(*snapshot.deviceState, edit.change.key, edit.change.value));
                        }
                    }
                    for (const auto& edit : batch)
                    {
                        const auto itr = std::find_if(pending.begin(), pending.end(), [&edit](const auto& entry)
                                                      { return entry.change.key == edit.change.key && entry.revision == edit.revision; });
                        if (itr != pending.end())
                        {
                            pending.erase(itr);
                        }
                    }
                    refreshSnapshotPendingLocked();
                    snapshot.state = ConnectionState::ready;
                    snapshot.lastError.reset();
                    if (!pending.empty() && !applyScheduled)
                    {
                        applyScheduled = true;
                        scheduleNext = true;
                    }
                }

                emitSnapshot();
                emitOperation(session, OperationKind::apply, status);
                if (scheduleNext)
                {
                    executor.post([this, session]
                                  { doApply(session); });
                }
            }
            else
            {
                {
                    std::lock_guard lock{mutex};
                    if (currentGeneration != session || !active.has_value())
                    {
                        return;
                    }
                    snapshot.state = ConnectionState::error;
                    snapshot.lastError = status.error();
                    refreshSnapshotPendingLocked();
                }
                emitSnapshot();
                emitOperation(session, OperationKind::apply, status);
            }
        }


        void doReload(SessionId session)
        {
            core::CancellationToken token;
            ProtocolSession* protocol = nullptr;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session || !active.has_value())
                {
                    return;
                }
                token = active->token;
                protocol = active->protocol.get();
            }

            auto result = protocol->readState(token, progressCallback(session));
            if (!isCurrent(session))
            {
                return;
            }

            if (result)
            {
                bool scheduleNext = false;
                {
                    std::lock_guard lock{mutex};
                    if (currentGeneration != session || !active.has_value())
                    {
                        return;
                    }
                    snapshot.deviceState = std::move(result.value());
                    snapshot.state = ConnectionState::ready;
                    snapshot.lastError.reset();
                    refreshSnapshotPendingLocked();
                    if (!pending.empty() && !applyScheduled)
                    {
                        applyScheduled = true;
                        scheduleNext = true;
                    }
                }
                emitSnapshot();
                emitOperation(session, OperationKind::reload, Status::success());
                if (scheduleNext)
                {
                    executor.post([this, session]
                                  { doApply(session); });
                }
            }
            else
            {
                {
                    std::lock_guard lock{mutex};
                    if (currentGeneration != session || !active.has_value())
                    {
                        return;
                    }
                    snapshot.state = ConnectionState::error;
                    snapshot.lastError = result.error();
                    refreshSnapshotPendingLocked();
                }
                emitSnapshot();
                emitOperation(session, OperationKind::reload, Status::failure(result.error()));
            }
        }


        void schedulePendingApplyIfNeeded(SessionId session)
        {
            bool schedule = false;
            {
                std::lock_guard lock{mutex};
                if (currentGeneration == session && active.has_value() && !pending.empty() && !applyScheduled)
                {
                    applyScheduled = true;
                    schedule = true;
                }
            }
            if (schedule)
            {
                executor.post([this, session]
                              { doApply(session); });
            }
        }


        void publishFailure(SessionId session, OperationKind kind, const Error& error)
        {
            {
                std::lock_guard lock{mutex};
                if (currentGeneration != session)
                {
                    return;
                }
                snapshot.state = ConnectionState::error;
                snapshot.lastError = error;
            }
            emitSnapshot();
            emitOperation(session, kind, Status::failure(error));
        }


        [[nodiscard]] bool isCurrent(SessionId session) const
        {
            std::lock_guard lock{mutex};
            return currentGeneration == session;
        }


        [[nodiscard]] bool canAutoApplyLocked() const noexcept
        {
            return snapshot.state != ConnectionState::disconnected && snapshot.state != ConnectionState::connecting && snapshot.state != ConnectionState::loading && snapshot.state != ConnectionState::disconnecting;
        }


        void storePendingLocked(ControlChange change)
        {
            const auto revision = ++nextRevision;
            const auto itr = std::find_if(pending.begin(), pending.end(), [&change](const auto& entry)
                                          { return entry.change.key == change.key; });
            if (itr != pending.end())
            {
                itr->change.value = std::move(change.value);
                itr->revision = revision;
            }
            else
            {
                pending.push_back(PendingEdit{std::move(change), revision});
            }
        }


        void refreshSnapshotPendingLocked()
        {
            snapshot.unappliedChanges.clear();
            snapshot.unappliedChanges.reserve(pending.size());
            for (const auto& edit : pending)
            {
                snapshot.unappliedChanges.push_back(edit.change);
            }
        }


        [[nodiscard]] ProgressCallback progressCallback(SessionId session)
        {
            return [this, session](const ProgressUpdate& update)
            {
                if (isCurrent(session))
                {
                    emitProgress(session, update);
                }
            };
        }


        void emitSnapshot()
        {
            SessionSnapshot copy;
            ApplicationListener current;
            {
                std::lock_guard lock{mutex};
                copy = snapshot;
                current = listener;
            }
            if (current.onSnapshot)
            {
                current.onSnapshot(copy);
            }
        }


        void emitProgress(SessionId session, const ProgressUpdate& update)
        {
            ApplicationListener current;
            {
                std::lock_guard lock{mutex};
                current = listener;
            }
            if (current.onProgress)
            {
                current.onProgress(SessionProgress{session, update});
            }
        }


        void emitOperation(SessionId session, OperationKind kind, const Status& status)
        {
            ApplicationListener current;
            {
                std::lock_guard lock{mutex};
                current = listener;
            }
            if (current.onOperation)
            {
                current.onOperation(OperationResult{session, kind, status});
            }
        }


        Executor& executor;
        core::Transport& transport;
        std::vector<ProtocolFamily*> families;
        ApplicationListener listener;

        mutable std::mutex mutex;
        SessionSnapshot snapshot;
        SessionId nextSessionId{0};
        SessionId currentGeneration{0};
        core::CancellationToken currentToken;
        std::optional<ActiveSession> active;
        std::vector<PendingEdit> pending;
        std::uint64_t nextRevision{0};
        bool applyScheduled{false};
    };


    ApplicationSession::ApplicationSession(Executor& executor, core::Transport& transport, std::vector<core::ProtocolFamily*> protocolFamilies, ApplicationListener listener)
        : impl_(std::make_unique<Impl>(executor, transport, std::move(protocolFamilies), std::move(listener)))
    {
    }


    ApplicationSession::~ApplicationSession() = default;


    void ApplicationSession::connect(core::DeviceInfo device)
    {
        impl_->connect(std::move(device));
    }


    void ApplicationSession::connect()
    {
        impl_->connectFirstAvailable();
    }


    void ApplicationSession::disconnect()
    {
        impl_->disconnect();
    }


    void ApplicationSession::setListener(ApplicationListener listener)
    {
        impl_->setListener(std::move(listener));
    }


    void ApplicationSession::submitControlChange(core::ControlChange change)
    {
        submitControlChanges(std::vector<core::ControlChange>{std::move(change)});
    }


    void ApplicationSession::submitControlChanges(std::vector<core::ControlChange> changes)
    {
        impl_->submitControlChanges(std::move(changes));
    }


    void ApplicationSession::cancelPendingChanges()
    {
        impl_->cancelPendingChanges();
    }


    void ApplicationSession::retryPendingChanges()
    {
        impl_->retryPendingChanges();
    }


    void ApplicationSession::reload()
    {
        impl_->reload();
    }


    SessionSnapshot ApplicationSession::snapshot() const
    {
        return impl_->currentSnapshot();
    }
}
