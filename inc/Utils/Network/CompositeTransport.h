//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_COMPOSITE_TRANSPORT_H
#define SR_ENGINE_UTILS_NETWORK_COMPOSITE_TRANSPORT_H

#include <Utils/Network/Transport.h>

namespace SR_NETWORK_NS {
    /// Несколько транспортов как один: Listen слушает на всех, ID соединений общие.
    /// Так сервер одинаково принимает удаленных игроков и локального через Loopback.
    /// Connect идет через первый добавленный транспорт
    class SR_COMMON_DLL_API CompositeTransport : public ITransport {
    public:
        CompositeTransport() = default;
        ~CompositeTransport() override;

    public:
        /// Транспорт переходит во владение составного
        void AddTransport(ITransport* pTransport);

        /// Успех, только если слушают все транспорты
        bool Listen(uint16_t port) override;
        SR_NODISCARD ConnectionId Connect(StringView address, uint16_t port) override;
        void Disconnect(ConnectionId connection) override;
        bool Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) override;
        void Poll(Vector<TransportEvent>& events) override;
        bool RecycleBuffer(Vector<uint8_t>& data) override;
        void Shutdown() override;
        SR_NODISCARD float_t GetRoundTripTime(ConnectionId connection) const override;
        SR_NODISCARD bool IsDatagramActive(ConnectionId connection) const override;
        SR_NODISCARD uint32_t GetMaxDatagramMessageSize(ConnectionId connection) const override;

    private:
        static constexpr SizeType NO_ROUTE = static_cast<SizeType>(-1);

        struct Route {
            ConnectionId id = INVALID_CONNECTION_ID;
            uint32_t transport = 0;
            ConnectionId childId = INVALID_CONNECTION_ID;
        };

    private:
        SR_NODISCARD const Route* FindRoute(ConnectionId id) const;
        SR_NODISCARD SizeType FindRouteIndex(uint32_t transport, ConnectionId childId) const;

    private:
        Vector<ITransport*> m_transports;
        Vector<Route> m_routes;
        Vector<TransportEvent> m_childEvents;

        ConnectionId m_nextConnectionId = 1;

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_COMPOSITE_TRANSPORT_H
