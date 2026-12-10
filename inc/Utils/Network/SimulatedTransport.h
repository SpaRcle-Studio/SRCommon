//
// Created by Monika on 03.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_SIMULATED_TRANSPORT_H
#define SR_ENGINE_UTILS_NETWORK_SIMULATED_TRANSPORT_H

#include <Utils/Network/Transport.h>

#include <Utils/Types/Time.h>

namespace SR_NETWORK_NS {
    struct SimulatedConditions {
        /// Задержка в каждую сторону, секунды: время туда и обратно растет на удвоенную
        float_t latency = 0.f;
        /// Случайное отклонение задержки в обе стороны, секунды
        float_t jitter = 0.f;
        /// Доля потерянных сообщений 0..1 в каждую сторону, только для ненадежного канала
        float_t lossRate = 0.f;

        SR_NODISCARD bool IsIdeal() const noexcept { return latency <= 0.f && jitter <= 0.f && lossRate <= 0.f; }
    };

    /// Плохая сеть поверх любого транспорта, для проверки: задерживает исходящие и входящие сообщения и теряет
    /// ненадежные. Надежные сообщения и события соединения не обгоняют друг друга. Без условий ничего не меняет
    class SR_COMMON_DLL_API SimulatedTransport : public ITransport {
    public:
        /// Транспорт переходит во владение
        explicit SimulatedTransport(ITransport* pTransport);
        ~SimulatedTransport() override;

    public:
        void SetConditions(const SimulatedConditions& conditions) { m_conditions = conditions; }
        SR_NODISCARD const SimulatedConditions& GetConditions() const noexcept { return m_conditions; }

        bool Listen(uint16_t port) override;
        SR_NODISCARD ConnectionId Connect(StringView address, uint16_t port) override;
        /// Отложенные исходящие сообщения соединения отправляются сразу: отключение не теряет уже отправленное
        void Disconnect(ConnectionId connection) override;
        /// Отложенное сообщение считается отправленным, даже если соединение закроется раньше
        bool Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) override;
        void Poll(Vector<TransportEvent>& events) override;
        bool RecycleBuffer(Vector<uint8_t>& data) override { return m_pTransport->RecycleBuffer(data); }
        void Shutdown() override;
        /// С добавленной задержкой
        SR_NODISCARD float_t GetRoundTripTime(ConnectionId connection) const override;
        SR_NODISCARD bool IsDatagramActive(ConnectionId connection) const override;
        SR_NODISCARD uint32_t GetMaxDatagramMessageSize(ConnectionId connection) const override;

    private:
        struct DelayedMessage {
            double_t time = 0.0;
            ConnectionId connection = INVALID_CONNECTION_ID;
            NetworkChannel channel = NetworkChannel::Reliable;
            Vector<uint8_t> data;
        };

        struct DelayedEvent {
            double_t time = 0.0;
            TransportEvent event;
        };

        /// Время последнего отложенного надежного сообщения соединения: следующее не может прийти раньше
        struct ReliableTime {
            ConnectionId connection = INVALID_CONNECTION_ID;
            double_t outgoing = 0.0;
            double_t incoming = 0.0;
        };

    private:
        SR_NODISCARD double_t GetTime() const;
        SR_NODISCARD double_t GetDelay();
        SR_NODISCARD bool IsLost();
        SR_NODISCARD double_t NextUnitRandom();
        ReliableTime& GetReliableTime(ConnectionId connection);
        void RemoveReliableTime(ConnectionId connection);

        void SendDue(double_t now);

    private:
        ITransport* m_pTransport = nullptr;
        SimulatedConditions m_conditions;

        /// В порядке отправки: у надежных одного соединения время не убывает
        Vector<DelayedMessage> m_outgoing;
        Vector<DelayedEvent> m_incoming;
        Vector<TransportEvent> m_events;
        Vector<ReliableTime> m_reliableTimes;

        uint64_t m_randomState = 0x9E3779B97F4A7C15ull;
        SR_HTYPES_NS::Time::ClockT::time_point m_startTime = SR_HTYPES_NS::Time::ClockT::now();

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_SIMULATED_TRANSPORT_H
