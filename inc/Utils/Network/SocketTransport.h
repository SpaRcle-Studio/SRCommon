//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_SOCKET_TRANSPORT_H
#define SR_ENGINE_UTILS_NETWORK_SOCKET_TRANSPORT_H

#include <Utils/Network/Transport.h>
#include <Utils/Network/SocketBackend.h>

#include <Utils/Types/Time.h>

namespace SR_NETWORK_NS {
    struct SocketTransportSettings {
        /// Подключение отклоняется с VersionMismatch, если у сторон версии различаются
        uint64_t applicationVersion = 0;
        /// Должен совпадать у обеих сторон: сообщение больше лимита получателя разрывает соединение
        uint32_t maxMessageSize = 16 * 1024 * 1024;
        /// Неотправленные данные копятся, пока другая сторона их не читает; сверх лимита соединение разрывается
        uint32_t maxSendBufferSize = 64 * 1024 * 1024;
        uint32_t maxConnections = 64;
        /// Включает подключение и рукопожатие
        float_t connectTimeout = 5.f;
        float_t pingInterval = 1.f;
        float_t timeout = 10.f;
    };

    /// Транспорт поверх TCP-сокетов ISocketBackend: кадры, рукопожатие с версиями, ping, таймауты и лимиты.
    /// Ненадежный канал пока тоже идет по TCP
    class SR_COMMON_DLL_API SocketTransport : public ITransport {
    public:
        explicit SocketTransport(const SocketTransportSettings& settings);
        ~SocketTransport() override;

    public:
        /// Порт 0 - любой свободный, см. GetListenPort
        bool Listen(uint16_t port) override;
        SR_NODISCARD ConnectionId Connect(StringView address, uint16_t port) override;
        void Disconnect(ConnectionId connection) override;
        bool Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) override;
        void Poll(Vector<TransportEvent>& events) override;
        /// Неотправленные данные теряются
        void Shutdown() override;
        SR_NODISCARD float_t GetRoundTripTime(ConnectionId connection) const override;

        SR_NODISCARD uint16_t GetListenPort() const;

    private:
        /// Меняется при несовместимых изменениях формата кадров
        static constexpr uint16_t TRANSPORT_VERSION = 1;
        static constexpr uint32_t PROTOCOL_MAGIC = 0x544E5253;
        /// Размер тела (uint32) и тип кадра (uint8), числа в little-endian
        static constexpr uint32_t FRAME_HEADER_SIZE = 5;
        static constexpr uint32_t HELLO_SIZE = 14;
        static constexpr uint32_t PING_SIZE = 8;
        /// Сколько ждать, пока другая сторона дочитает данные и закроет соединение после Disconnect
        static constexpr double_t CLOSE_TIMEOUT = 2.0;

        enum class FrameType : uint8_t {
            Hello = 1,
            Welcome,
            Reject,
            Ping,
            Pong,
            Reliable,
            Unreliable
        };

        enum class ConnectionState : uint8_t {
            Connecting,
            Handshake,
            Open,
            Closing
        };

        struct Connection {
            ConnectionId id = INVALID_CONNECTION_ID;
            SocketId socket = INVALID_SOCKET_ID;
            ConnectionState state = ConnectionState::Connecting;
            bool isIncoming = false;
            bool isClosed = false;

            Vector<uint8_t> received;

            double_t stateTime = 0.0;
            double_t lastReceiveTime = 0.0;
            double_t lastPingTime = 0.0;
            float_t roundTripTime = 0.f;
        };

    private:
        SR_NODISCARD double_t GetTime() const;
        SR_NODISCARD Connection* FindConnection(ConnectionId id) const;
        SR_NODISCARD Connection* FindConnectionBySocket(SocketId socket) const;
        SR_NODISCARD uint32_t GetOpenConnectionsCount() const;
        Connection* AddConnection(SocketId socket, ConnectionState state, bool isIncoming);

        void HandleSocketEvent(SocketEvent& event);
        void ParseFrames(Connection* pConnection);
        void HandleFrame(Connection* pConnection, FrameType type, const uint8_t* pData, uint32_t size);
        void HandleHello(Connection* pConnection, const uint8_t* pData);
        void UpdateRoundTripTime(Connection* pConnection, const uint8_t* pData);
        void CheckTimeouts();

        void OpenConnection(Connection* pConnection);
        void Reject(Connection* pConnection, DisconnectReason reason);
        void BeginClosing(Connection* pConnection);
        void Drop(Connection* pConnection, DisconnectReason reason);
        void CloseConnection(Connection* pConnection);

        bool SendFrame(Connection* pConnection, FrameType type, const void* pData, uint32_t size);
        void SendPing(Connection* pConnection, double_t now);
        void PushEvent(TransportEventType type, ConnectionId id, DisconnectReason reason);

        SR_NODISCARD static uint64_t ReadLittleEndian(const uint8_t* pData, uint32_t bytes);
        static void WriteLittleEndian(uint8_t* pData, uint64_t value, uint32_t bytes);

    private:
        SocketTransportSettings m_settings;
        ISocketBackend* m_pBackend = nullptr;

        Vector<Connection*> m_connections;
        Vector<SocketEvent> m_socketEvents;
        Vector<TransportEvent> m_events;

        SR_HTYPES_NS::Time::ClockT::time_point m_startTime = SR_HTYPES_NS::Time::ClockT::now();
        ConnectionId m_nextConnectionId = 1;

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_SOCKET_TRANSPORT_H
