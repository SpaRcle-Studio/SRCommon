//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_SOCKET_BACKEND_H
#define SR_ENGINE_UTILS_NETWORK_SOCKET_BACKEND_H

#include <Utils/Common/NonCopyable.h>
#include <Utils/Types/Vector.h>
#include <Utils/Types/String.h>

namespace SR_NETWORK_NS {
    using SocketId = uint32_t;

    static constexpr SocketId INVALID_SOCKET_ID = 0;

    enum class SocketEventType : uint8_t {
        /// Входящее соединение, чтение уже идет
        Accepted,
        /// Исходящее соединение установлено, чтение уже идет
        Connected,
        Received,
        /// Последнее событие сокета
        Closed
    };

    enum class SocketCloseReason : uint8_t {
        /// Конец потока или сброс другой стороной
        Remote,
        /// Не удалось разрешить адрес или подключиться
        Refused,
        Error
    };

    struct SocketEvent {
        SocketEventType type = SocketEventType::Received;
        SocketId socket = INVALID_SOCKET_ID;
        SocketCloseReason reason = SocketCloseReason::Remote;
        Vector<uint8_t> data;
    };

    /// Неблокирующие TCP-сокеты конкретной сетевой библиотеки. Без своих потоков:
    /// сеть обрабатывается внутри Poll, все методы вызываются из одного потока
    class SR_COMMON_DLL_API ISocketBackend : public NonCopyable {
    public:
        ~ISocketBackend() override = default;

        /// nullptr - движок собран без сетевой библиотеки
        SR_NODISCARD static ISocketBackend* Create();

    public:
        /// Порт 0 - любой свободный, см. GetListenPort
        virtual bool Listen(uint16_t port) = 0;
        virtual void StopListening() = 0;
        SR_NODISCARD virtual uint16_t GetListenPort() const = 0;

        /// Результат - событие Connected или Closed с причиной Refused
        SR_NODISCARD virtual SocketId Connect(StringView host, uint16_t port) = 0;

        /// Данные копируются в очередь отправки сокета
        virtual void Send(SocketId socket, const void* pData, SizeType size) = 0;
        SR_NODISCARD virtual SizeType GetPendingSendSize(SocketId socket) const = 0;

        /// Отправляет очередь и закрывает передачу. Чтение продолжается до события Closed
        virtual void ShutdownSend(SocketId socket) = 0;

        /// Сразу и без событий по этому сокету, неотправленные данные теряются
        virtual void Close(SocketId socket) = 0;

        /// Дописывает в events все накопившиеся события
        virtual void Poll(Vector<SocketEvent>& events) = 0;

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_SOCKET_BACKEND_H
