//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_TRANSPORT_H
#define SR_ENGINE_UTILS_NETWORK_TRANSPORT_H

#include <Utils/Common/Enumerations.h>
#include <Utils/Common/NonCopyable.h>
#include <Utils/Types/Vector.h>
#include <Utils/Types/String.h>

namespace SR_NETWORK_NS {
    using ConnectionId = uint32_t;

    static constexpr ConnectionId INVALID_CONNECTION_ID = 0;

    /// Reliable доставляет все сообщения соединения по порядку, Unreliable может терять и переставлять их
    SR_ENUM_NS_CLASS_T(NetworkChannel, uint8_t,
        Reliable,
        Unreliable
    )

    SR_ENUM_NS_CLASS_T(TransportEventType, uint8_t,
        Connected,
        Disconnected,
        Message
    )

    SR_ENUM_NS_CLASS_T(DisconnectReason, uint8_t,
        None,
        Remote,
        Refused,
        Timeout,
        VersionMismatch,
        Error
    )

    struct TransportEvent {
        TransportEventType type = TransportEventType::Message;
        ConnectionId connection = INVALID_CONNECTION_ID;
        NetworkChannel channel = NetworkChannel::Reliable;
        DisconnectReason reason = DisconnectReason::None;
        Vector<uint8_t> data;
    };

    /// Передает сообщения целиком, границы сообщений сохраняются. ID соединений локальны для каждого транспорта.
    /// Все методы вызываются из одного потока - того, что зовет Poll
    class SR_COMMON_DLL_API ITransport : public NonCopyable {
    public:
        ~ITransport() override = default;

    public:
        virtual bool Listen(uint16_t port) = 0;

        /// Подключение асинхронное: результат приходит в Poll событием Connected или Disconnected с этим ID.
        /// INVALID_CONNECTION_ID - транспорт не умеет подключаться вовсе
        SR_NODISCARD virtual ConnectionId Connect(StringView address, uint16_t port) = 0;

        /// Событие Disconnected приходит только другой стороне
        virtual void Disconnect(ConnectionId connection) = 0;

        /// false - соединения нет. Потеря на ненадежном канале не ошибка
        virtual bool Send(ConnectionId connection, NetworkChannel channel, const void* pData, uint32_t size) = 0;

        /// Дописывает в events все накопившиеся события
        virtual void Poll(Vector<TransportEvent>& events) = 0;

        /// Забирает буфер данных обработанного события для следующих сообщений; false - буфер не нужен
        virtual bool RecycleBuffer(Vector<uint8_t>& /* data */) { return false; }

        virtual void Shutdown() = 0;

        /// Сглаженное время туда и обратно в секундах, 0 - еще не измерено или соединения нет
        SR_NODISCARD virtual float_t GetRoundTripTime(ConnectionId connection) const = 0;

        /// Ненадежные сообщения соединения сейчас идут датаграммами, отдельно от надежных
        SR_NODISCARD virtual bool IsDatagramActive(ConnectionId connection) const { return false; }

        /// Самое большое ненадежное сообщение, которое доходит одной датаграммой; больше идет вместе с надежными.
        /// 0 - ограничения нет
        SR_NODISCARD virtual uint32_t GetMaxDatagramMessageSize(ConnectionId connection) const { return 0; }

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_TRANSPORT_H
