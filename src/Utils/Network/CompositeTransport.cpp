//
// Created by Monika on 02.12.2026.
//

#include <Utils/Network/CompositeTransport.h>

namespace SR_NETWORK_NS {
    CompositeTransport::~CompositeTransport() {
        for (auto&& pTransport : m_transports) {
            delete pTransport;
        }
    }

    void CompositeTransport::AddTransport(ITransport* pTransport) {
        SRAssert(pTransport);
        m_transports.emplace_back(pTransport);
    }

    bool CompositeTransport::Listen(uint16_t port) {
        for (auto&& pTransport : m_transports) {
            if (!pTransport->Listen(port)) {
                Shutdown();
                return false;
            }
        }

        return !m_transports.empty();
    }

    ConnectionId CompositeTransport::Connect(StringView address, uint16_t port) {
        if (m_transports.empty()) {
            SR_ERROR("CompositeTransport::Connect() : there are no transports!");
            return INVALID_CONNECTION_ID;
        }

        const ConnectionId childId = m_transports[0]->Connect(address, port);
        if (childId == INVALID_CONNECTION_ID) {
            return INVALID_CONNECTION_ID;
        }

        Route route;
        route.id = m_nextConnectionId++;
        route.transport = 0;
        route.childId = childId;
        m_routes.emplace_back(route);

        return route.id;
    }

    void CompositeTransport::Disconnect(ConnectionId connection) {
        for (SizeType i = 0; i < m_routes.size(); ++i) {
            if (m_routes[i].id == connection) {
                m_transports[m_routes[i].transport]->Disconnect(m_routes[i].childId);
                m_routes.erase(m_routes.begin() + i);
                return;
            }
        }
    }

    bool CompositeTransport::Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) {
        const Route* pRoute = FindRoute(connection);
        if (!pRoute) {
            return false;
        }

        return m_transports[pRoute->transport]->Send(pRoute->childId, channel, pData, size);
    }

    void CompositeTransport::Poll(Vector<TransportEvent>& events) {
        for (uint32_t transport = 0; transport < static_cast<uint32_t>(m_transports.size()); ++transport) {
            m_transports[transport]->Poll(m_childEvents);

            for (auto&& event : m_childEvents) {
                SizeType routeIndex = FindRouteIndex(transport, event.connection);

                if (routeIndex == NO_ROUTE && event.type == TransportEventType::Connected) {
                    Route route;
                    route.id = m_nextConnectionId++;
                    route.transport = transport;
                    route.childId = event.connection;
                    m_routes.emplace_back(route);
                    routeIndex = m_routes.size() - 1;
                }

                /// Соединение уже отключено локально
                if (routeIndex == NO_ROUTE) {
                    continue;
                }

                event.connection = m_routes[routeIndex].id;

                if (event.type == TransportEventType::Disconnected) {
                    m_routes.erase(m_routes.begin() + routeIndex);
                }

                events.emplace_back(std::move(event));
            }

            m_childEvents.clear();
        }
    }

    bool CompositeTransport::RecycleBuffer(Vector<uint8_t>& data) {
        for (auto&& pTransport : m_transports) {
            if (pTransport->RecycleBuffer(data)) {
                return true;
            }
        }
        return false;
    }

    void CompositeTransport::Shutdown() {
        for (auto&& pTransport : m_transports) {
            pTransport->Shutdown();
        }

        m_routes.clear();
    }

    float_t CompositeTransport::GetRoundTripTime(ConnectionId connection) const {
        const Route* pRoute = FindRoute(connection);
        if (!pRoute) {
            return 0.f;
        }

        return m_transports[pRoute->transport]->GetRoundTripTime(pRoute->childId);
    }

    bool CompositeTransport::IsDatagramActive(ConnectionId connection) const {
        const Route* pRoute = FindRoute(connection);
        return pRoute && m_transports[pRoute->transport]->IsDatagramActive(pRoute->childId);
    }

    uint32_t CompositeTransport::GetMaxDatagramMessageSize(ConnectionId connection) const {
        const Route* pRoute = FindRoute(connection);
        return pRoute ? m_transports[pRoute->transport]->GetMaxDatagramMessageSize(pRoute->childId) : 0;
    }

    const CompositeTransport::Route* CompositeTransport::FindRoute(ConnectionId id) const {
        for (auto&& route : m_routes) {
            if (route.id == id) {
                return &route;
            }
        }

        return nullptr;
    }

    SizeType CompositeTransport::FindRouteIndex(uint32_t transport, ConnectionId childId) const {
        for (SizeType i = 0; i < m_routes.size(); ++i) {
            if (m_routes[i].transport == transport && m_routes[i].childId == childId) {
                return i;
            }
        }

        return NO_ROUTE;
    }
}
