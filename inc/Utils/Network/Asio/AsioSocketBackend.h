//
// Created by Monika on 02.12.2026.
//

#ifndef SR_ENGINE_UTILS_NETWORK_ASIO_SOCKET_BACKEND_H
#define SR_ENGINE_UTILS_NETWORK_ASIO_SOCKET_BACKEND_H

#include <Utils/Network/SocketBackend.h>

#include <asio/io_context.hpp>
#include <asio/ip/tcp.hpp>
#include <asio/ip/udp.hpp>

namespace SR_NETWORK_NS {
    class AsioSocketBackend : public ISocketBackend {
    public:
        AsioSocketBackend();
        ~AsioSocketBackend() override;

    public:
        bool Listen(uint16_t port) override;
        void StopListening() override;
        SR_NODISCARD uint16_t GetListenPort() const override;

        SR_NODISCARD SocketId Connect(StringView host, uint16_t port) override;

        void Send(SocketId socket, const void* pData, SizeType size) override;
        SR_NODISCARD SizeType GetPendingSendSize(SocketId socket) const override;
        void ShutdownSend(SocketId socket) override;
        void Close(SocketId socket) override;

        bool GetRemoteAddress(SocketId socket, SocketAddress& address) const override;

        bool OpenDatagrams(uint16_t port) override;
        void CloseDatagrams() override;
        SR_NODISCARD bool IsDatagramsOpen() const override { return m_datagramSocket.is_open(); }
        SR_NODISCARD uint16_t GetDatagramPort() const override;
        void SendDatagram(const SocketAddress& address, const void* pData, SizeType size) override;

        void Poll(Vector<SocketEvent>& events) override;

    private:
        static constexpr SizeType READ_CHUNK_SIZE = 16 * 1024;
        /// Больше любой датаграммы, которую шлет транспорт: длиннее - обрезаются и отбрасываются
        static constexpr SizeType DATAGRAM_BUFFER_SIZE = 2048;

        struct Socket {
            explicit Socket(asio::io_context& context);
            explicit Socket(asio::ip::tcp::socket&& acceptedSocket);

            asio::ip::tcp::socket socket;
            SocketId id = INVALID_SOCKET_ID;
            bool isConnected = false;
            bool isClosed = false;
            bool isWriting = false;
            bool isShutdownRequested = false;
            /// Обработчики асинхронных операций держат указатель на сокет, удалять можно только при нуле
            uint32_t pendingOperations = 0;

            std::array<uint8_t, READ_CHUNK_SIZE> readChunk { };
            Vector<uint8_t> sendQueue;
            /// Отдан в async_write и не меняется до его завершения
            Vector<uint8_t> sending;
        };

    private:
        SR_NODISCARD Socket* FindSocket(SocketId id) const;
        Socket* AddSocket(Socket* pSocket);

        void StartAccept();
        void OnAccepted(const asio::error_code& error, asio::ip::tcp::socket&& socket);
        void OnResolved(Socket* pSocket, const asio::error_code& error, const asio::ip::tcp::resolver::results_type& endpoints);
        void OnConnected(Socket* pSocket, const asio::error_code& error);

        void StartRead(Socket* pSocket);
        void OnRead(Socket* pSocket, const asio::error_code& error, SizeType bytes);
        void StartWrite(Socket* pSocket);
        void OnWrite(Socket* pSocket, const asio::error_code& error);

        void StartReceiveDatagram();
        void OnDatagramReceived(const asio::error_code& error, SizeType bytes);

        void PushEvent(SocketEventType type, SocketId id, SocketCloseReason reason);
        void Fail(Socket* pSocket, SocketCloseReason reason);
        void CloseAll();

        static void CloseSocket(Socket* pSocket);
        SR_NODISCARD static SocketCloseReason GetReason(const asio::error_code& error);

        SR_NODISCARD static SocketAddress ToSocketAddress(const asio::ip::address& ip, uint16_t port);
        SR_NODISCARD static asio::ip::udp::endpoint ToEndpoint(const SocketAddress& address);

    private:
        asio::io_context m_context;
        asio::ip::tcp::acceptor m_acceptor;
        asio::ip::tcp::resolver m_resolver;

        asio::ip::udp::socket m_datagramSocket;
        asio::ip::udp::endpoint m_datagramSender;
        std::array<uint8_t, DATAGRAM_BUFFER_SIZE> m_datagramBuffer { };

        Vector<Socket*> m_sockets;
        Vector<SocketEvent> m_events;

        SocketId m_nextSocketId = 1;
        bool m_isAccepting = false;
        bool m_isReceivingDatagram = false;

    };
}

#endif //SR_ENGINE_UTILS_NETWORK_ASIO_SOCKET_BACKEND_H
