//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_LOOPBACK_TRANSPORT_H
#define SR_ENGINE_UTILS_NETWORK_LOOPBACK_TRANSPORT_H

#include <Utils/Network/Transport.h>

#include <Utils/Types/Map.h>
#include <Utils/Types/Time.h>

namespace SR_NETWORK_NS {
    class LoopbackTransport;

    struct LoopbackConditions {
        /// Задержка в одну сторону, секунды
        float_t latency = 0.f;
        /// Случайное отклонение задержки в обе стороны, секунды
        float_t jitter = 0.f;
        /// Доля потерянных сообщений 0..1, только для ненадежного канала
        float_t lossRate = 0.f;
    };

    /// Среда LoopbackTransport внутри процесса: порты, условия доставки, время.
    /// Должна жить дольше всех транспортов, созданных на ней
    class SR_COMMON_DLL_API LoopbackNetwork : public NonCopyable {
        friend class LoopbackTransport;
    public:
        LoopbackNetwork() = default;
        ~LoopbackNetwork() override = default;

    public:
        void SetConditions(const LoopbackConditions& conditions);
        void SetSeed(uint64_t seed);

        /// Время доставки берется отсюда, а не из часов - для тестов с задержкой без ожидания
        void SetManualTime(double_t seconds);

    private:
        SR_NODISCARD double_t GetTime() const;
        SR_NODISCARD double_t GetDelay();
        SR_NODISCARD bool IsLost();
        SR_NODISCARD double_t NextUnitRandom();

    private:
        mutable std::mutex m_mutex;

        Map<uint16_t, LoopbackTransport*> m_listeners;
        LoopbackConditions m_conditions;

        uint64_t m_randomState = 0x9E3779B97F4A7C15ull;

        SR_HTYPES_NS::Time::ClockT::time_point m_startTime = SR_HTYPES_NS::Time::ClockT::now();
        double_t m_manualTime = 0.0;
        bool m_isManualTime = false;
        /// Буферы данных доставленных сообщений: Send переиспользует их вместо выделения
        Vector<Vector<uint8_t>> m_freeBuffers;

    };

    class SR_COMMON_DLL_API LoopbackTransport : public ITransport {
    public:
        explicit LoopbackTransport(LoopbackNetwork* pNetwork);
        ~LoopbackTransport() override;

    public:
        bool Listen(uint16_t port) override;
        SR_NODISCARD ConnectionId Connect(StringView address, uint16_t port) override;
        void Disconnect(ConnectionId connection) override;
        bool Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) override;
        void Poll(Vector<TransportEvent>& events) override;
        bool RecycleBuffer(Vector<uint8_t>& data) override;
        void Shutdown() override;
        SR_NODISCARD float_t GetRoundTripTime(ConnectionId connection) const override;

    private:
        struct Link {
            ConnectionId id = INVALID_CONNECTION_ID;
            LoopbackTransport* pPeer = nullptr;
            ConnectionId peerId = INVALID_CONNECTION_ID;
            /// Надежное сообщение не может прийти раньше предыдущего
            double_t lastReliableDelivery = 0.0;
            /// Другая сторона отключилась, но событие еще в пути
            bool isClosed = false;
        };

        struct PendingEvent {
            double_t deliveryTime = 0.0;
            TransportEvent event;
        };

    private:
        SR_NODISCARD Link* FindLink(ConnectionId connection);
        void RemoveLink(ConnectionId connection);
        void DisconnectLocked(ConnectionId connection);
        void Enqueue(double_t deliveryTime, TransportEvent&& event);

    private:
        LoopbackNetwork* m_pNetwork = nullptr;

        Vector<Link> m_links;
        /// Отсортированы по времени доставки, при равном времени - по порядку добавления
        Vector<PendingEvent> m_pending;

        ConnectionId m_nextConnectionId = 1;
        uint16_t m_listenPort = 0;
        bool m_isListening = false;

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_LOOPBACK_TRANSPORT_H
