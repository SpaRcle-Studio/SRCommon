//
// Created by Monika on 03.12.2026.
//

#include <Utils/Network/SimulatedTransport.h>

namespace SR_NETWORK_NS {
    SimulatedTransport::SimulatedTransport(ITransport* pTransport)
        : ITransport()
        , m_pTransport(pTransport)
    { }

    SimulatedTransport::~SimulatedTransport() {
        delete m_pTransport;
    }

    bool SimulatedTransport::Listen(uint16_t port) {
        return m_pTransport->Listen(port);
    }

    ConnectionId SimulatedTransport::Connect(StringView address, uint16_t port) {
        return m_pTransport->Connect(address, port);
    }

    void SimulatedTransport::Disconnect(ConnectionId connection) {
        for (SizeType i = 0; i < m_outgoing.size(); ) {
            auto&& message = m_outgoing[i];
            if (message.connection != connection) {
                ++i;
                continue;
            }

            m_pTransport->Send(connection, message.channel, message.data.data(), static_cast<uint32_t>(message.data.size()));
            m_outgoing.erase(m_outgoing.begin() + i);
        }

        /// Как у транспорта: после Disconnect событий этого соединения нет
        for (SizeType i = 0; i < m_incoming.size(); ) {
            if (m_incoming[i].event.connection == connection) {
                m_incoming.erase(m_incoming.begin() + i);
            }
            else {
                ++i;
            }
        }

        RemoveReliableTime(connection);
        m_pTransport->Disconnect(connection);
    }

    bool SimulatedTransport::Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) {
        if (m_conditions.IsIdeal() && m_outgoing.empty()) {
            return m_pTransport->Send(connection, channel, pData, size);
        }

        const bool isReliable = channel == NetworkChannel::Reliable;
        if (!isReliable && IsLost()) {
            return true;
        }

        double_t time = GetTime() + GetDelay();
        if (isReliable) {
            auto&& reliableTime = GetReliableTime(connection);
            time = SR_MAX(time, reliableTime.outgoing);
            reliableTime.outgoing = time;
        }

        auto&& message = m_outgoing.emplace_back();
        message.time = time;
        message.connection = connection;
        message.channel = channel;
        message.data.resize(size);

        if (size > 0) {
            memcpy(message.data.data(), pData, size);
        }

        return true;
    }

    void SimulatedTransport::Poll(Vector<TransportEvent>& events) {
        const double_t now = GetTime();

        SendDue(now);

        m_pTransport->Poll(m_events);

        for (auto&& event : m_events) {
            if (m_conditions.IsIdeal() && m_incoming.empty()) {
                events.emplace_back(std::move(event));
                continue;
            }

            const bool isUnreliable = event.type == TransportEventType::Message && event.channel == NetworkChannel::Unreliable;
            if (isUnreliable && IsLost()) {
                continue;
            }

            double_t time = now + GetDelay();
            if (!isUnreliable) {
                auto&& reliableTime = GetReliableTime(event.connection);
                time = SR_MAX(time, reliableTime.incoming);
                reliableTime.incoming = time;
            }

            auto&& delayed = m_incoming.emplace_back();
            delayed.time = time;
            delayed.event = std::move(event);
        }

        m_events.clear();

        /// У надежных одного соединения время не убывает: не наступившее не задерживает другие соединения
        for (SizeType i = 0; i < m_incoming.size(); ) {
            if (m_incoming[i].time > now) {
                ++i;
                continue;
            }

            const bool isDisconnected = m_incoming[i].event.type == TransportEventType::Disconnected;
            const ConnectionId connection = m_incoming[i].event.connection;

            events.emplace_back(std::move(m_incoming[i].event));
            m_incoming.erase(m_incoming.begin() + i);

            if (isDisconnected) {
                RemoveReliableTime(connection);
            }
        }
    }

    void SimulatedTransport::Shutdown() {
        m_outgoing.clear();
        m_incoming.clear();
        m_reliableTimes.clear();
        m_pTransport->Shutdown();
    }

    float_t SimulatedTransport::GetRoundTripTime(ConnectionId connection) const {
        const float_t roundTripTime = m_pTransport->GetRoundTripTime(connection);
        if (roundTripTime <= 0.f) {
            return roundTripTime;
        }

        return roundTripTime + SR_MAX(m_conditions.latency, 0.f) * 2.f;
    }

    bool SimulatedTransport::IsDatagramActive(ConnectionId connection) const {
        return m_pTransport->IsDatagramActive(connection);
    }

    uint32_t SimulatedTransport::GetMaxDatagramMessageSize(ConnectionId connection) const {
        return m_pTransport->GetMaxDatagramMessageSize(connection);
    }

    double_t SimulatedTransport::GetTime() const {
        return std::chrono::duration<double_t>(SR_HTYPES_NS::Time::ClockT::now() - m_startTime).count();
    }

    double_t SimulatedTransport::GetDelay() {
        const double_t jitter = static_cast<double_t>(SR_MAX(m_conditions.jitter, 0.f)) * (NextUnitRandom() * 2.0 - 1.0);
        return SR_MAX(static_cast<double_t>(m_conditions.latency) + jitter, 0.0);
    }

    bool SimulatedTransport::IsLost() {
        return m_conditions.lossRate > 0.f && NextUnitRandom() < static_cast<double_t>(m_conditions.lossRate);
    }

    double_t SimulatedTransport::NextUnitRandom() {
        /// xorshift64: глобальный Random не трогается, а исход не зависит от остального кода
        m_randomState ^= m_randomState << 13;
        m_randomState ^= m_randomState >> 7;
        m_randomState ^= m_randomState << 17;
        return static_cast<double_t>(m_randomState >> 11) / static_cast<double_t>(1ull << 53);
    }

    SimulatedTransport::ReliableTime& SimulatedTransport::GetReliableTime(ConnectionId connection) {
        for (auto&& reliableTime : m_reliableTimes) {
            if (reliableTime.connection == connection) {
                return reliableTime;
            }
        }

        auto&& reliableTime = m_reliableTimes.emplace_back();
        reliableTime.connection = connection;

        return reliableTime;
    }

    void SimulatedTransport::RemoveReliableTime(ConnectionId connection) {
        for (auto&& pIt = m_reliableTimes.begin(); pIt != m_reliableTimes.end(); ++pIt) {
            if (pIt->connection == connection) {
                m_reliableTimes.erase(pIt);
                return;
            }
        }
    }

    void SimulatedTransport::SendDue(double_t now) {
        for (SizeType i = 0; i < m_outgoing.size(); ) {
            auto&& message = m_outgoing[i];
            if (message.time > now) {
                ++i;
                continue;
            }

            m_pTransport->Send(message.connection, message.channel, message.data.data(), static_cast<uint32_t>(message.data.size()));
            m_outgoing.erase(m_outgoing.begin() + i);
        }
    }
}
