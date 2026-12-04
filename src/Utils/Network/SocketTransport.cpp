//
// Created by Monika on 02.12.2026.
//

#include <Utils/Network/SocketTransport.h>
#include <Utils/Common/Numeric.h>

namespace SR_NETWORK_NS {
    SocketTransport::SocketTransport(const SocketTransportSettings& settings)
        : ITransport()
        , m_settings(settings)
        , m_pBackend(ISocketBackend::Create())
    { }

    SocketTransport::~SocketTransport() {
        SocketTransport::Shutdown();
        delete m_pBackend;
    }

    bool SocketTransport::Listen(uint16_t port) {
        if (!m_pBackend) {
            SR_ERROR("SocketTransport::Listen() : the engine is built without a network library!");
            return false;
        }

        /// Номер UDP-порта тот же, что у TCP: клиент берет его из адреса соединения. Свободный TCP-порт может быть
        /// запрещен для UDP (в Windows - исключенные диапазоны портов), поэтому сначала выбирается UDP-порт
        if (port == 0 && !m_pBackend->IsDatagramsOpen()) {
            for (uint32_t attempt = 0; attempt < FREE_PORT_ATTEMPTS; ++attempt) {
                if (!m_pBackend->OpenDatagrams(0)) {
                    break;
                }

                if (m_pBackend->Listen(m_pBackend->GetDatagramPort())) {
                    return true;
                }

                m_pBackend->CloseDatagrams();
            }
        }

        if (!m_pBackend->Listen(port)) {
            SR_ERROR("SocketTransport::Listen() : failed to listen on port {}!", port);
            return false;
        }

        if (!m_pBackend->IsDatagramsOpen() && !m_pBackend->OpenDatagrams(m_pBackend->GetListenPort())) {
            SR_WARN("SocketTransport::Listen() : unreliable messages will go over TCP");
        }

        return true;
    }

    ConnectionId SocketTransport::Connect(StringView address, uint16_t port) {
        if (!m_pBackend) {
            SR_ERROR("SocketTransport::Connect() : the engine is built without a network library!");
            return INVALID_CONNECTION_ID;
        }

        const SocketId socket = m_pBackend->Connect(address, port);
        if (socket == INVALID_SOCKET_ID) {
            return INVALID_CONNECTION_ID;
        }

        return AddConnection(socket, ConnectionState::Connecting, false)->id;
    }

    void SocketTransport::Disconnect(ConnectionId connection) {
        Connection* pConnection = FindConnection(connection);
        if (!pConnection || pConnection->state == ConnectionState::Closing) {
            return;
        }

        for (SizeType i = 0; i < m_events.size(); ) {
            if (m_events[i].connection == connection) {
                m_events.erase(m_events.begin() + i);
            }
            else {
                ++i;
            }
        }

        if (pConnection->state == ConnectionState::Connecting) {
            CloseConnection(pConnection);
            return;
        }

        BeginClosing(pConnection);
    }

    bool SocketTransport::Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) {
        Connection* pConnection = FindConnection(connection);
        if (!pConnection || pConnection->state != ConnectionState::Open) {
            return false;
        }

        if (size > m_settings.maxMessageSize) {
            SR_ERROR("SocketTransport::Send() : message size {} exceeds the limit {}!", size, m_settings.maxMessageSize);
            return false;
        }

        if (channel == NetworkChannel::Unreliable && CanSendDatagram(pConnection, size)) {
            SendDatagram(pConnection, DatagramType::Message, pData, size);
            return true;
        }

        const FrameType type = channel == NetworkChannel::Reliable ? FrameType::Reliable : FrameType::Unreliable;
        return SendFrame(pConnection, type, pData, size);
    }

    void SocketTransport::Poll(Vector<TransportEvent>& events) {
        SR_TRACY_ZONE;

        if (!m_pBackend) {
            return;
        }

        m_pBackend->Poll(m_socketEvents);

        for (auto&& event : m_socketEvents) {
            HandleSocketEvent(event);
        }

        m_socketEvents.clear();

        CheckTimeouts();

        for (SizeType i = 0; i < m_connections.size(); ) {
            Connection* pConnection = m_connections[i];
            if (pConnection->isClosed) {
                delete pConnection;
                m_connections.erase(m_connections.begin() + i);
            }
            else {
                ++i;
            }
        }

        for (auto&& event : m_events) {
            events.emplace_back(std::move(event));
        }

        m_events.clear();
    }

    void SocketTransport::Shutdown() {
        if (m_pBackend) {
            m_pBackend->StopListening();
            m_pBackend->CloseDatagrams();
        }

        for (auto&& pConnection : m_connections) {
            if (!pConnection->isClosed) {
                m_pBackend->Close(pConnection->socket);
            }
            delete pConnection;
        }

        m_connections.clear();
        m_events.clear();
    }

    float_t SocketTransport::GetRoundTripTime(ConnectionId connection) const {
        Connection* pConnection = FindConnection(connection);
        if (!pConnection || pConnection->state != ConnectionState::Open) {
            return 0.f;
        }

        return pConnection->roundTripTime;
    }

    uint16_t SocketTransport::GetListenPort() const {
        return m_pBackend ? m_pBackend->GetListenPort() : static_cast<uint16_t>(0);
    }

    bool SocketTransport::IsDatagramActive(ConnectionId connection) const {
        Connection* pConnection = FindConnection(connection);
        return pConnection && pConnection->state == ConnectionState::Open && pConnection->isDatagramActive;
    }

    double_t SocketTransport::GetTime() const {
        return std::chrono::duration<double_t>(SR_HTYPES_NS::Time::ClockT::now() - m_startTime).count();
    }

    SocketTransport::Connection* SocketTransport::FindConnection(ConnectionId id) const {
        for (auto&& pConnection : m_connections) {
            if (pConnection->id == id && !pConnection->isClosed) {
                return pConnection;
            }
        }

        return nullptr;
    }

    SocketTransport::Connection* SocketTransport::FindConnectionBySocket(SocketId socket) const {
        for (auto&& pConnection : m_connections) {
            if (pConnection->socket == socket && !pConnection->isClosed) {
                return pConnection;
            }
        }

        return nullptr;
    }

    SocketTransport::Connection* SocketTransport::FindConnectionByToken(uint64_t token) const {
        for (auto&& pConnection : m_connections) {
            if (pConnection->token == token && !pConnection->isClosed) {
                return pConnection;
            }
        }

        return nullptr;
    }

    uint32_t SocketTransport::GetOpenConnectionsCount() const {
        uint32_t count = 0;

        for (auto&& pConnection : m_connections) {
            if (!pConnection->isClosed && pConnection->state == ConnectionState::Open) {
                ++count;
            }
        }

        return count;
    }

    SocketTransport::Connection* SocketTransport::AddConnection(SocketId socket, ConnectionState state, bool isIncoming) {
        auto&& pConnection = new Connection();
        pConnection->id = m_nextConnectionId++;
        pConnection->socket = socket;
        pConnection->state = state;
        pConnection->isIncoming = isIncoming;
        pConnection->stateTime = GetTime();
        pConnection->lastReceiveTime = pConnection->stateTime;

        m_connections.emplace_back(pConnection);

        return pConnection;
    }

    void SocketTransport::HandleSocketEvent(SocketEvent& event) {
        if (event.type == SocketEventType::Accepted) {
            AddConnection(event.socket, ConnectionState::Handshake, true);
            return;
        }

        if (event.type == SocketEventType::Datagram) {
            HandleDatagram(event);
            return;
        }

        Connection* pConnection = FindConnectionBySocket(event.socket);
        if (!pConnection) {
            return;
        }

        switch (event.type) {
            case SocketEventType::Connected: {
                pConnection->state = ConnectionState::Handshake;
                pConnection->lastReceiveTime = GetTime();

                std::array<uint8_t, HELLO_SIZE> hello { };
                WriteLittleEndian(hello.data(), PROTOCOL_MAGIC, 4);
                WriteLittleEndian(hello.data() + 4, TRANSPORT_VERSION, 2);
                WriteLittleEndian(hello.data() + 6, m_settings.applicationVersion, 8);
                SendFrame(pConnection, FrameType::Hello, hello.data(), HELLO_SIZE);
                break;
            }
            case SocketEventType::Received: {
                pConnection->lastReceiveTime = GetTime();

                /// После Disconnect данные дочитываются и выбрасываются, пока другая сторона не закроет соединение
                if (pConnection->state == ConnectionState::Closing) {
                    break;
                }

                auto&& received = pConnection->received;
                if (received.empty()) {
                    received.swap(event.data);
                }
                else {
                    const SizeType offset = received.size();

                    /// resize выделяет ровно запрошенное, при частом дописывании это квадратичное копирование
                    if (offset + event.data.size() > received.capacity()) {
                        received.reserve(SR_MAX(offset + event.data.size(), received.capacity() * 2));
                    }

                    received.resize(offset + event.data.size());
                    memcpy(received.data() + offset, event.data.data(), event.data.size());
                }

                ParseFrames(pConnection);
                break;
            }
            case SocketEventType::Closed: {
                if (pConnection->state == ConnectionState::Closing) {
                    CloseConnection(pConnection);
                    break;
                }

                DisconnectReason reason = DisconnectReason::Error;

                if (!pConnection->isIncoming && pConnection->state != ConnectionState::Open) {
                    reason = DisconnectReason::Refused;
                }
                else if (event.reason == SocketCloseReason::Remote) {
                    reason = DisconnectReason::Remote;
                }

                Drop(pConnection, reason);
                break;
            }
            default:
                break;
        }
    }

    void SocketTransport::ParseFrames(Connection* pConnection) {
        auto&& received = pConnection->received;
        SizeType offset = 0;

        while (!pConnection->isClosed && pConnection->state != ConnectionState::Closing && received.size() - offset >= FRAME_HEADER_SIZE) {
            const uint8_t* pFrame = received.data() + offset;
            const auto size = static_cast<uint32_t>(ReadLittleEndian(pFrame, 4));
            const auto type = static_cast<FrameType>(pFrame[4]);

            /// До рукопожатия неизвестная сторона не может заставить выделить большой буфер
            const uint32_t maxSize = pConnection->state == ConnectionState::Open ? m_settings.maxMessageSize : HELLO_SIZE;
            if (size > maxSize) {
                SR_WARN("SocketTransport::ParseFrames() : connection {} sent a frame of {} bytes, the limit is {}", pConnection->id, size, maxSize);
                Drop(pConnection, DisconnectReason::Error);
                return;
            }

            if (received.size() - offset - FRAME_HEADER_SIZE < size) {
                break;
            }

            HandleFrame(pConnection, type, pFrame + FRAME_HEADER_SIZE, size);
            offset += FRAME_HEADER_SIZE + size;
        }

        if (!pConnection->isClosed && offset > 0) {
            received.erase(received.begin(), received.begin() + offset);
        }
    }

    void SocketTransport::HandleFrame(Connection* pConnection, FrameType type, const uint8_t* pData, uint32_t size) {
        const bool isHandshake = pConnection->state == ConnectionState::Handshake;
        const bool isOpen = pConnection->state == ConnectionState::Open;

        switch (type) {
            case FrameType::Hello:
                if (pConnection->isIncoming && isHandshake && size == HELLO_SIZE) {
                    HandleHello(pConnection, pData);
                    return;
                }
                break;
            case FrameType::Welcome:
                if (!pConnection->isIncoming && isHandshake && size == WELCOME_SIZE) {
                    HandleWelcome(pConnection, pData);
                    return;
                }
                break;
            case FrameType::Reject:
                if (!pConnection->isIncoming && isHandshake && size == 1) {
                    const bool isVersionMismatch = pData[0] == static_cast<uint8_t>(DisconnectReason::VersionMismatch);
                    Drop(pConnection, isVersionMismatch ? DisconnectReason::VersionMismatch : DisconnectReason::Refused);
                    return;
                }
                break;
            case FrameType::Ping:
                if (isOpen && size == PING_SIZE) {
                    SendFrame(pConnection, FrameType::Pong, pData, size);
                    return;
                }
                break;
            case FrameType::Pong:
                if (isOpen && size == PING_SIZE) {
                    UpdateRoundTripTime(pConnection, pData);
                    return;
                }
                break;
            case FrameType::Reliable:
            case FrameType::Unreliable:
                if (isOpen) {
                    TransportEvent event;
                    event.type = TransportEventType::Message;
                    event.connection = pConnection->id;
                    event.channel = type == FrameType::Reliable ? NetworkChannel::Reliable : NetworkChannel::Unreliable;

                    if (size > 0) {
                        event.data.resize(size);
                        memcpy(event.data.data(), pData, size);
                    }

                    m_events.emplace_back(std::move(event));
                    return;
                }
                break;
            default:
                break;
        }

        SR_WARN("SocketTransport::HandleFrame() : connection {} sent an unexpected frame {}", pConnection->id, static_cast<uint32_t>(type));
        Drop(pConnection, DisconnectReason::Error);
    }

    void SocketTransport::HandleHello(Connection* pConnection, const uint8_t* pData) {
        /// Не наш протокол: событий по неподтвержденным соединениям нет, просто закрываем
        if (ReadLittleEndian(pData, 4) != PROTOCOL_MAGIC) {
            Drop(pConnection, DisconnectReason::Error);
            return;
        }

        const auto transportVersion = static_cast<uint16_t>(ReadLittleEndian(pData + 4, 2));
        const uint64_t applicationVersion = ReadLittleEndian(pData + 6, 8);

        if (transportVersion != TRANSPORT_VERSION || applicationVersion != m_settings.applicationVersion) {
            SR_LOG("SocketTransport::HandleHello() : rejected connection {}: version {}.{}, expected {}.{}",
                pConnection->id, transportVersion, applicationVersion, TRANSPORT_VERSION, m_settings.applicationVersion
            );
            Reject(pConnection, DisconnectReason::VersionMismatch);
            return;
        }

        if (GetOpenConnectionsCount() >= m_settings.maxConnections) {
            SR_LOG("SocketTransport::HandleHello() : rejected connection {}: the limit of {} connections is reached", pConnection->id, m_settings.maxConnections);
            Reject(pConnection, DisconnectReason::Refused);
            return;
        }

        pConnection->token = m_pBackend->IsDatagramsOpen() ? GenerateToken() : 0;

        std::array<uint8_t, WELCOME_SIZE> welcome { };
        WriteLittleEndian(welcome.data(), pConnection->token, WELCOME_SIZE);
        SendFrame(pConnection, FrameType::Welcome, welcome.data(), WELCOME_SIZE);

        OpenConnection(pConnection);
    }

    void SocketTransport::HandleWelcome(Connection* pConnection, const uint8_t* pData) {
        OpenConnection(pConnection);

        const uint64_t token = ReadLittleEndian(pData, WELCOME_SIZE);
        if (token == 0) {
            return;
        }

        if (!m_pBackend->IsDatagramsOpen() && !m_pBackend->OpenDatagrams(0)) {
            SR_WARN("SocketTransport::HandleWelcome() : unreliable messages of connection {} will go over TCP", pConnection->id);
            return;
        }

        if (!m_pBackend->GetRemoteAddress(pConnection->socket, pConnection->datagramAddress)) {
            return;
        }

        pConnection->token = token;
        UpdateDatagrams(pConnection, GetTime());
    }

    void SocketTransport::UpdateRoundTripTime(Connection* pConnection, const uint8_t* pData) {
        const double_t sentTime = static_cast<double_t>(ReadLittleEndian(pData, PING_SIZE)) / 1000000.0;
        const auto sample = static_cast<float_t>(SR_MAX(GetTime() - sentTime, 0.0));

        if (pConnection->roundTripTime > 0.f) {
            pConnection->roundTripTime += (sample - pConnection->roundTripTime) * 0.125f;
        }
        else {
            pConnection->roundTripTime = sample;
        }
    }

    void SocketTransport::CheckTimeouts() {
        const double_t now = GetTime();

        for (auto&& pConnection : m_connections) {
            if (pConnection->isClosed) {
                continue;
            }

            switch (pConnection->state) {
                case ConnectionState::Connecting:
                case ConnectionState::Handshake:
                    if (now - pConnection->stateTime > m_settings.connectTimeout) {
                        Drop(pConnection, DisconnectReason::Timeout);
                    }
                    break;
                case ConnectionState::Open:
                    if (now - pConnection->lastReceiveTime > m_settings.timeout) {
                        SR_WARN("SocketTransport::CheckTimeouts() : connection {} timed out", pConnection->id);
                        Drop(pConnection, DisconnectReason::Timeout);
                    }
                    else if (now - pConnection->lastPingTime >= m_settings.pingInterval) {
                        SendPing(pConnection, now);
                    }

                    if (!pConnection->isClosed && pConnection->token != 0) {
                        UpdateDatagrams(pConnection, now);
                    }
                    break;
                case ConnectionState::Closing:
                    if (now - pConnection->stateTime > CLOSE_TIMEOUT) {
                        CloseConnection(pConnection);
                    }
                    break;
            }
        }
    }

    void SocketTransport::HandleDatagram(SocketEvent& event) {
        auto&& data = event.data;
        if (data.size() < DATAGRAM_HEADER_SIZE) {
            return;
        }

        const uint64_t token = ReadLittleEndian(data.data(), 8);
        const auto type = static_cast<DatagramType>(data[8]);

        /// Чужие и запоздавшие датаграммы закрытых соединений просто не нужны
        Connection* pConnection = token == 0 ? nullptr : FindConnectionByToken(token);
        if (!pConnection || pConnection->state != ConnectionState::Open) {
            return;
        }

        pConnection->lastDatagramReceiveTime = GetTime();

        const bool wasActive = pConnection->isDatagramActive;

        if (pConnection->isIncoming) {
            /// NAT мог сменить внешний порт клиента
            pConnection->datagramAddress = event.address;
            /// Привязку клиент шлет, только пока не получает датаграммы сервера
            pConnection->isDatagramActive = type != DatagramType::Bind;

            if (type == DatagramType::Bind) {
                SendDatagram(pConnection, DatagramType::BindAck, nullptr, 0);
            }
        }
        else if (!wasActive) {
            pConnection->isDatagramActive = true;
            /// Что его датаграммы доходят, сервер узнает только от клиента
            SendDatagram(pConnection, DatagramType::Keepalive, nullptr, 0);
        }

        if (!wasActive && pConnection->isDatagramActive) {
            SR_LOG("SocketTransport::HandleDatagram() : unreliable messages of connection {} go over UDP", pConnection->id);
        }

        if (type != DatagramType::Message) {
            return;
        }

        TransportEvent transportEvent;
        transportEvent.type = TransportEventType::Message;
        transportEvent.connection = pConnection->id;
        transportEvent.channel = NetworkChannel::Unreliable;
        transportEvent.data.resize(data.size() - DATAGRAM_HEADER_SIZE);

        if (!transportEvent.data.empty()) {
            memcpy(transportEvent.data.data(), data.data() + DATAGRAM_HEADER_SIZE, transportEvent.data.size());
        }

        m_events.emplace_back(std::move(transportEvent));
    }

    void SocketTransport::UpdateDatagrams(Connection* pConnection, double_t now) {
        if (pConnection->isDatagramActive && now - pConnection->lastDatagramReceiveTime > DATAGRAM_TIMEOUT) {
            SR_LOG("SocketTransport::UpdateDatagrams() : UDP of connection {} does not respond, unreliable messages go over TCP", pConnection->id);
            pConnection->isDatagramActive = false;
        }

        /// Сервер знает адрес клиента только после его первой датаграммы
        if (pConnection->isIncoming) {
            if (pConnection->datagramAddress.IsValid() && now - pConnection->lastDatagramSendTime >= m_settings.pingInterval) {
                SendDatagram(pConnection, DatagramType::Keepalive, nullptr, 0);
            }
            return;
        }

        if (pConnection->isDatagramActive) {
            if (now - pConnection->lastDatagramSendTime >= m_settings.pingInterval) {
                SendDatagram(pConnection, DatagramType::Keepalive, nullptr, 0);
            }
            return;
        }

        if (now - pConnection->lastDatagramSendTime >= DATAGRAM_BIND_INTERVAL) {
            SendDatagram(pConnection, DatagramType::Bind, nullptr, 0);
        }
    }

    bool SocketTransport::CanSendDatagram(const Connection* pConnection, uint32_t size) const {
        return pConnection->isDatagramActive && static_cast<uint64_t>(size) + DATAGRAM_HEADER_SIZE <= MAX_DATAGRAM_SIZE;
    }

    void SocketTransport::SendDatagram(Connection* pConnection, DatagramType type, const void* pData, uint32_t size) {
        m_datagram.resize(DATAGRAM_HEADER_SIZE + size);
        WriteLittleEndian(m_datagram.data(), pConnection->token, 8);
        m_datagram[8] = static_cast<uint8_t>(type);

        if (size > 0) {
            memcpy(m_datagram.data() + DATAGRAM_HEADER_SIZE, pData, size);
        }

        m_pBackend->SendDatagram(pConnection->datagramAddress, m_datagram.data(), m_datagram.size());
        pConnection->lastDatagramSendTime = GetTime();
    }

    uint64_t SocketTransport::GenerateToken() const {
        /// По токену находится соединение датаграммы: он не должен совпадать с токеном другого соединения
        uint64_t token = 0;
        while (token == 0 || FindConnectionByToken(token)) {
            token = SR_UTILS_NS::Random::Instance().UInt64();
        }

        return token;
    }

    void SocketTransport::OpenConnection(Connection* pConnection) {
        pConnection->state = ConnectionState::Open;
        PushEvent(TransportEventType::Connected, pConnection->id, DisconnectReason::None);
        SendPing(pConnection, GetTime());
    }

    void SocketTransport::Reject(Connection* pConnection, DisconnectReason reason) {
        const auto code = static_cast<uint8_t>(reason);
        SendFrame(pConnection, FrameType::Reject, &code, 1);
        BeginClosing(pConnection);
    }

    void SocketTransport::BeginClosing(Connection* pConnection) {
        pConnection->state = ConnectionState::Closing;
        pConnection->stateTime = GetTime();
        m_pBackend->ShutdownSend(pConnection->socket);
    }

    void SocketTransport::Drop(Connection* pConnection, DisconnectReason reason) {
        /// Событие получает только тот, кто знал о соединении: клиент - всегда, сервер - после рукопожатия
        const bool isKnown = !pConnection->isIncoming || pConnection->state == ConnectionState::Open;

        if (isKnown && pConnection->state != ConnectionState::Closing) {
            PushEvent(TransportEventType::Disconnected, pConnection->id, reason);
        }

        CloseConnection(pConnection);
    }

    void SocketTransport::CloseConnection(Connection* pConnection) {
        pConnection->isClosed = true;
        m_pBackend->Close(pConnection->socket);
    }

    bool SocketTransport::SendFrame(Connection* pConnection, FrameType type, const void* pData, uint32_t size) {
        const SizeType pendingSize = m_pBackend->GetPendingSendSize(pConnection->socket);
        if (pendingSize + FRAME_HEADER_SIZE + size > m_settings.maxSendBufferSize) {
            SR_WARN("SocketTransport::SendFrame() : connection {} does not receive data, {} bytes are pending", pConnection->id, pendingSize);
            Drop(pConnection, DisconnectReason::Error);
            return false;
        }

        std::array<uint8_t, FRAME_HEADER_SIZE> header { };
        WriteLittleEndian(header.data(), size, 4);
        header[4] = static_cast<uint8_t>(type);

        m_pBackend->Send(pConnection->socket, header.data(), FRAME_HEADER_SIZE);

        if (size > 0) {
            m_pBackend->Send(pConnection->socket, pData, size);
        }

        return true;
    }

    void SocketTransport::SendPing(Connection* pConnection, double_t now) {
        pConnection->lastPingTime = now;

        std::array<uint8_t, PING_SIZE> payload { };
        WriteLittleEndian(payload.data(), static_cast<uint64_t>(now * 1000000.0), PING_SIZE);
        SendFrame(pConnection, FrameType::Ping, payload.data(), PING_SIZE);
    }

    void SocketTransport::PushEvent(TransportEventType type, ConnectionId id, DisconnectReason reason) {
        TransportEvent event;
        event.type = type;
        event.connection = id;
        event.reason = reason;
        m_events.emplace_back(std::move(event));
    }

    uint64_t SocketTransport::ReadLittleEndian(const uint8_t* pData, uint32_t bytes) {
        uint64_t value = 0;

        for (uint32_t i = 0; i < bytes; ++i) {
            value |= static_cast<uint64_t>(pData[i]) << (i * 8);
        }

        return value;
    }

    void SocketTransport::WriteLittleEndian(uint8_t* pData, uint64_t value, uint32_t bytes) {
        for (uint32_t i = 0; i < bytes; ++i) {
            pData[i] = static_cast<uint8_t>(value >> (i * 8));
        }
    }
}
