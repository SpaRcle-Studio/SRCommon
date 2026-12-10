//
// Created by Monika on 02.12.2026.
//

#include <Utils/Network/LoopbackTransport.h>

namespace SR_NETWORK_NS {
    void LoopbackNetwork::SetConditions(const LoopbackConditions& conditions) {
        std::lock_guard lock(m_mutex);
        m_conditions = conditions;
    }

    void LoopbackNetwork::SetSeed(uint64_t seed) {
        std::lock_guard lock(m_mutex);
        /// xorshift не выходит из нулевого состояния
        m_randomState = seed != 0 ? seed : 0x9E3779B97F4A7C15ull;
    }

    void LoopbackNetwork::SetManualTime(double_t seconds) {
        std::lock_guard lock(m_mutex);
        m_manualTime = seconds;
        m_isManualTime = true;
    }

    double_t LoopbackNetwork::GetTime() const {
        if (m_isManualTime) {
            return m_manualTime;
        }

        return std::chrono::duration<double_t>(SR_HTYPES_NS::Time::ClockT::now() - m_startTime).count();
    }

    double_t LoopbackNetwork::NextUnitRandom() {
        /// Свой генератор с сидом: потери и разброс задержки повторяются от запуска к запуску
        m_randomState ^= m_randomState >> 12;
        m_randomState ^= m_randomState << 25;
        m_randomState ^= m_randomState >> 27;
        const uint64_t value = m_randomState * 0x2545F4914F6CDD1Dull;

        return static_cast<double_t>(value >> 11) / static_cast<double_t>(1ull << 53);
    }

    double_t LoopbackNetwork::GetDelay() {
        double_t delay = static_cast<double_t>(m_conditions.latency);

        if (m_conditions.jitter > 0.f) {
            delay += (NextUnitRandom() * 2.0 - 1.0) * static_cast<double_t>(m_conditions.jitter);
        }

        return SR_MAX(delay, 0.0);
    }

    bool LoopbackNetwork::IsLost() {
        return m_conditions.lossRate > 0.f && NextUnitRandom() < static_cast<double_t>(m_conditions.lossRate);
    }

    LoopbackTransport::LoopbackTransport(LoopbackNetwork* pNetwork)
        : ITransport()
        , m_pNetwork(pNetwork)
    {
        SRAssert(m_pNetwork);
    }

    LoopbackTransport::~LoopbackTransport() {
        LoopbackTransport::Shutdown();
    }

    bool LoopbackTransport::Listen(uint16_t port) {
        std::lock_guard lock(m_pNetwork->m_mutex);

        if (m_isListening) {
            SR_ERROR("LoopbackTransport::Listen() : already listening on port {}!", m_listenPort);
            return false;
        }

        if (m_pNetwork->m_listeners.contains(port)) {
            SR_ERROR("LoopbackTransport::Listen() : port {} is already in use!", port);
            return false;
        }

        m_pNetwork->m_listeners.insert(port, this);
        m_listenPort = port;
        m_isListening = true;

        return true;
    }

    ConnectionId LoopbackTransport::Connect(StringView, uint16_t port) {
        std::lock_guard lock(m_pNetwork->m_mutex);

        const ConnectionId id = m_nextConnectionId++;
        const double_t now = m_pNetwork->GetTime();
        const double_t requestTime = now + m_pNetwork->GetDelay();

        auto&& listenerIt = m_pNetwork->m_listeners.find(port);
        if (listenerIt == m_pNetwork->m_listeners.end() || listenerIt->second == this) {
            TransportEvent event;
            event.type = TransportEventType::Disconnected;
            event.connection = id;
            event.reason = DisconnectReason::Refused;
            Enqueue(requestTime, std::move(event));
            return id;
        }

        LoopbackTransport* pListener = listenerIt->second;
        const ConnectionId peerId = pListener->m_nextConnectionId++;

        /// Клиент узнает о подключении после ответа сервера
        const double_t answerTime = requestTime + m_pNetwork->GetDelay();

        Link link;
        link.id = id;
        link.pPeer = pListener;
        link.peerId = peerId;
        link.lastReliableDelivery = requestTime;
        m_links.emplace_back(link);

        Link peerLink;
        peerLink.id = peerId;
        peerLink.pPeer = this;
        peerLink.peerId = id;
        peerLink.lastReliableDelivery = answerTime;
        pListener->m_links.emplace_back(peerLink);

        TransportEvent listenerEvent;
        listenerEvent.type = TransportEventType::Connected;
        listenerEvent.connection = peerId;
        pListener->Enqueue(requestTime, std::move(listenerEvent));

        TransportEvent clientEvent;
        clientEvent.type = TransportEventType::Connected;
        clientEvent.connection = id;
        Enqueue(answerTime, std::move(clientEvent));

        return id;
    }

    void LoopbackTransport::Disconnect(ConnectionId connection) {
        std::lock_guard lock(m_pNetwork->m_mutex);
        DisconnectLocked(connection);
    }

    bool LoopbackTransport::Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) {
        std::lock_guard lock(m_pNetwork->m_mutex);

        Link* pLink = FindLink(connection);
        if (!pLink) {
            return false;
        }

        /// Другая сторона уже отключилась: сообщение теряется, как в сети, ошибку покажет событие Disconnected
        if (pLink->isClosed) {
            return true;
        }

        double_t deliveryTime = m_pNetwork->GetTime() + m_pNetwork->GetDelay();

        if (channel == NetworkChannel::Reliable) {
            deliveryTime = SR_MAX(deliveryTime, pLink->lastReliableDelivery);
            pLink->lastReliableDelivery = deliveryTime;
        }
        else if (m_pNetwork->IsLost()) {
            return true;
        }

        TransportEvent event;
        event.type = TransportEventType::Message;
        event.connection = pLink->peerId;
        event.channel = channel;

        if (size > 0) {
            if (!m_pNetwork->m_freeBuffers.empty()) {
                event.data = std::move(m_pNetwork->m_freeBuffers.back());
                m_pNetwork->m_freeBuffers.pop_back();
            }
            event.data.resize(size);
            memcpy(event.data.data(), pData, size);
        }

        pLink->pPeer->Enqueue(deliveryTime, std::move(event));

        return true;
    }

    void LoopbackTransport::Poll(Vector<TransportEvent>& events) {
        std::lock_guard lock(m_pNetwork->m_mutex);

        const double_t now = m_pNetwork->GetTime();

        SR_UTILS_NS::SizeType delivered = 0;
        for (; delivered < m_pending.size() && m_pending[delivered].deliveryTime <= now; ++delivered) {
            auto&& event = m_pending[delivered].event;

            /// После локального Disconnect события этого соединения уже не нужны.
            /// Отказ в подключении приходит по соединению, которого не было
            const bool isRefused = event.type == TransportEventType::Disconnected && event.reason == DisconnectReason::Refused;
            if (!isRefused && !FindLink(event.connection)) {
                continue;
            }

            if (event.type == TransportEventType::Disconnected) {
                RemoveLink(event.connection);
            }

            events.emplace_back(std::move(event));
        }

        if (delivered > 0) {
            m_pending.erase(m_pending.begin(), m_pending.begin() + delivered);
        }
    }

    bool LoopbackTransport::RecycleBuffer(Vector<uint8_t>& data) {
        /// Ограничение пула: всплеск сообщений не должен навсегда удерживать память
        static constexpr SizeType MaxFreeBuffers = 64;

        if (data.capacity() == 0) {
            return false;
        }

        std::lock_guard lock(m_pNetwork->m_mutex);
        if (m_pNetwork->m_freeBuffers.size() >= MaxFreeBuffers) {
            return false;
        }

        data.clear();
        m_pNetwork->m_freeBuffers.emplace_back(std::move(data));
        return true;
    }

    void LoopbackTransport::Shutdown() {
        std::lock_guard lock(m_pNetwork->m_mutex);

        while (!m_links.empty()) {
            DisconnectLocked(m_links[0].id);
        }

        if (m_isListening) {
            m_pNetwork->m_listeners.erase(m_listenPort);
            m_isListening = false;
        }

        m_pending.clear();
    }

    float_t LoopbackTransport::GetRoundTripTime(ConnectionId connection) const {
        std::lock_guard lock(m_pNetwork->m_mutex);

        for (auto&& link : m_links) {
            if (link.id == connection) {
                return m_pNetwork->m_conditions.latency * 2.f;
            }
        }

        return 0.f;
    }

    LoopbackTransport::Link* LoopbackTransport::FindLink(ConnectionId connection) {
        for (auto&& link : m_links) {
            if (link.id == connection) {
                return &link;
            }
        }

        return nullptr;
    }

    void LoopbackTransport::RemoveLink(ConnectionId connection) {
        for (auto it = m_links.begin(); it != m_links.end(); ++it) {
            if (it->id == connection) {
                m_links.erase(it);
                return;
            }
        }
    }

    void LoopbackTransport::DisconnectLocked(ConnectionId connection) {
        Link* pLink = FindLink(connection);
        if (!pLink) {
            return;
        }

        const Link link = *pLink;
        RemoveLink(connection);

        if (link.isClosed) {
            return;
        }

        Link* pPeerLink = link.pPeer->FindLink(link.peerId);
        if (!pPeerLink) {
            return;
        }

        pPeerLink->isClosed = true;

        TransportEvent event;
        event.type = TransportEventType::Disconnected;
        event.connection = link.peerId;
        event.reason = DisconnectReason::Remote;

        /// Не раньше уже отправленных надежных сообщений
        const double_t deliveryTime = SR_MAX(m_pNetwork->GetTime() + m_pNetwork->GetDelay(), link.lastReliableDelivery);
        link.pPeer->Enqueue(deliveryTime, std::move(event));
    }

    void LoopbackTransport::Enqueue(double_t deliveryTime, TransportEvent&& event) {
        SR_UTILS_NS::SizeType index = m_pending.size();
        while (index > 0 && m_pending[index - 1].deliveryTime > deliveryTime) {
            --index;
        }

        PendingEvent pending;
        pending.deliveryTime = deliveryTime;
        pending.event = std::move(event);

        m_pending.insert(m_pending.begin() + index, std::move(pending));
    }
}
