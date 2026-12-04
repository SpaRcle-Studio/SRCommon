//
// Created by Monika on 02.12.2026.
//

#include <Utils/Network/Asio/AsioSocketBackend.h>

#include <asio/connect.hpp>
#include <asio/write.hpp>

namespace SR_NETWORK_NS {
    AsioSocketBackend::Socket::Socket(asio::io_context& context)
        : socket(context)
    { }

    AsioSocketBackend::Socket::Socket(asio::ip::tcp::socket&& acceptedSocket)
        : socket(std::move(acceptedSocket))
    { }

    AsioSocketBackend::AsioSocketBackend()
        : ISocketBackend()
        , m_acceptor(m_context)
        , m_resolver(m_context)
        , m_datagramSocket(m_context)
    { }

    AsioSocketBackend::~AsioSocketBackend() {
        CloseAll();

        /// Отмененные операции должны завершиться до освобождения буферов, в которые пишет ОС
        m_context.restart();
        m_context.run_for(std::chrono::milliseconds(500));

        for (auto&& pSocket : m_sockets) {
            delete pSocket;
        }
    }

    bool AsioSocketBackend::Listen(uint16_t port) {
        if (m_acceptor.is_open()) {
            SR_ERROR("AsioSocketBackend::Listen() : already listening on port {}!", GetListenPort());
            return false;
        }

        const asio::ip::tcp::endpoint endpoint(asio::ip::tcp::v4(), port);

        asio::error_code error;
        m_acceptor.open(endpoint.protocol(), error);

    #ifndef SR_WIN32
        /// Иначе после перезапуска порт занят, пока старые соединения в TIME_WAIT.
        /// В Windows эта опция разрешает занять порт, который уже слушают
        if (!error) {
            m_acceptor.set_option(asio::socket_base::reuse_address(true), error);
        }
    #endif

        if (!error) {
            m_acceptor.bind(endpoint, error);
        }

        if (!error) {
            m_acceptor.listen(asio::socket_base::max_listen_connections, error);
        }

        if (error) {
            SR_ERROR("AsioSocketBackend::Listen() : failed to listen on port {}: {}", port, error.message());
            asio::error_code ignored;
            m_acceptor.close(ignored);
            return false;
        }

        StartAccept();

        return true;
    }

    void AsioSocketBackend::StopListening() {
        asio::error_code ignored;
        m_acceptor.close(ignored);
    }

    uint16_t AsioSocketBackend::GetListenPort() const {
        if (!m_acceptor.is_open()) {
            return 0;
        }

        asio::error_code error;
        const asio::ip::tcp::endpoint endpoint = m_acceptor.local_endpoint(error);

        return error ? static_cast<uint16_t>(0) : endpoint.port();
    }

    SocketId AsioSocketBackend::Connect(StringView host, uint16_t port) {
        Socket* pSocket = AddSocket(new Socket(m_context));

        /// Строки с завершающим нулем: резолвер копирует их себе
        const String hostName(host);
        std::array<char, 8> service { };
        SR_MAYBE_UNUSED auto&& portResult = std::to_chars(service.data(), service.data() + service.size() - 1, port);

        /// Без address_configured: с ним "localhost" не разрешается на машине без внешней сети
        ++pSocket->pendingOperations;
        m_resolver.async_resolve(hostName.c_str(), service.data(), asio::ip::resolver_base::numeric_service,
            [this, pSocket](const asio::error_code& error, const asio::ip::tcp::resolver::results_type& endpoints) {
                OnResolved(pSocket, error, endpoints);
            }
        );

        return pSocket->id;
    }

    void AsioSocketBackend::Send(SocketId id, const void* pData, SizeType size) {
        Socket* pSocket = FindSocket(id);
        if (!pSocket || pSocket->isShutdownRequested || size == 0) {
            return;
        }

        auto&& queue = pSocket->sendQueue;
        const SizeType offset = queue.size();

        /// resize выделяет ровно запрошенное, при частом дописывании это квадратичное копирование
        if (offset + size > queue.capacity()) {
            queue.reserve(SR_MAX(offset + size, queue.capacity() * 2));
        }

        queue.resize(offset + size);
        memcpy(queue.data() + offset, pData, size);

        StartWrite(pSocket);
    }

    SizeType AsioSocketBackend::GetPendingSendSize(SocketId id) const {
        Socket* pSocket = FindSocket(id);
        if (!pSocket) {
            return 0;
        }

        return pSocket->sendQueue.size() + pSocket->sending.size();
    }

    void AsioSocketBackend::ShutdownSend(SocketId id) {
        Socket* pSocket = FindSocket(id);
        if (!pSocket || pSocket->isShutdownRequested) {
            return;
        }

        pSocket->isShutdownRequested = true;

        if (pSocket->isConnected && !pSocket->isWriting) {
            asio::error_code ignored;
            pSocket->socket.shutdown(asio::ip::tcp::socket::shutdown_send, ignored);
        }
    }

    void AsioSocketBackend::Close(SocketId id) {
        if (Socket* pSocket = FindSocket(id)) {
            CloseSocket(pSocket);
        }
    }

    bool AsioSocketBackend::GetRemoteAddress(SocketId id, SocketAddress& address) const {
        Socket* pSocket = FindSocket(id);
        if (!pSocket || !pSocket->isConnected) {
            return false;
        }

        asio::error_code error;
        const asio::ip::tcp::endpoint endpoint = pSocket->socket.remote_endpoint(error);
        if (error) {
            return false;
        }

        address = ToSocketAddress(endpoint.address(), endpoint.port());

        return true;
    }

    bool AsioSocketBackend::OpenDatagrams(uint16_t port) {
        if (m_datagramSocket.is_open()) {
            SR_ERROR("AsioSocketBackend::OpenDatagrams() : the datagram socket is already open!");
            return false;
        }

        const asio::ip::udp::endpoint endpoint(asio::ip::udp::v4(), port);

        asio::error_code error;
        m_datagramSocket.open(endpoint.protocol(), error);

        if (!error) {
            m_datagramSocket.bind(endpoint, error);
        }

        /// Отправка не ждет буфер ОС: датаграмма, которую некуда положить, теряется
        if (!error) {
            m_datagramSocket.non_blocking(true, error);
        }

        if (error) {
            SR_WARN("AsioSocketBackend::OpenDatagrams() : failed to open a datagram socket on port {}: {}", port, error.message());
            asio::error_code ignored;
            m_datagramSocket.close(ignored);
            return false;
        }

        StartReceiveDatagram();

        return true;
    }

    void AsioSocketBackend::CloseDatagrams() {
        asio::error_code ignored;
        m_datagramSocket.close(ignored);
    }

    uint16_t AsioSocketBackend::GetDatagramPort() const {
        if (!m_datagramSocket.is_open()) {
            return 0;
        }

        asio::error_code error;
        const asio::ip::udp::endpoint endpoint = m_datagramSocket.local_endpoint(error);

        return error ? static_cast<uint16_t>(0) : endpoint.port();
    }

    void AsioSocketBackend::SendDatagram(const SocketAddress& address, const void* pData, SizeType size) {
        if (!m_datagramSocket.is_open() || !address.IsValid() || size == 0) {
            return;
        }

        asio::error_code ignored;
        m_datagramSocket.send_to(asio::buffer(pData, size), ToEndpoint(address), 0, ignored);
    }

    void AsioSocketBackend::Poll(Vector<SocketEvent>& events) {
        if (m_context.stopped()) {
            m_context.restart();
        }

        m_context.poll();

        StartAccept();
        StartReceiveDatagram();

        for (SizeType i = 0; i < m_sockets.size(); ) {
            Socket* pSocket = m_sockets[i];
            if (pSocket->isClosed && pSocket->pendingOperations == 0) {
                delete pSocket;
                m_sockets.erase(m_sockets.begin() + i);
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

    AsioSocketBackend::Socket* AsioSocketBackend::FindSocket(SocketId id) const {
        for (auto&& pSocket : m_sockets) {
            if (pSocket->id == id && !pSocket->isClosed) {
                return pSocket;
            }
        }

        return nullptr;
    }

    AsioSocketBackend::Socket* AsioSocketBackend::AddSocket(Socket* pSocket) {
        pSocket->id = m_nextSocketId++;
        m_sockets.emplace_back(pSocket);
        return pSocket;
    }

    void AsioSocketBackend::StartAccept() {
        if (m_isAccepting || !m_acceptor.is_open()) {
            return;
        }

        m_isAccepting = true;

        m_acceptor.async_accept([this](const asio::error_code& error, asio::ip::tcp::socket socket) {
            OnAccepted(error, std::move(socket));
        });
    }

    void AsioSocketBackend::OnAccepted(const asio::error_code& error, asio::ip::tcp::socket&& socket) {
        m_isAccepting = false;

        /// После ошибки прием возобновляется в следующем Poll, иначе poll может зациклиться на ней
        if (error) {
            if (error != asio::error::operation_aborted) {
                SR_WARN("AsioSocketBackend::OnAccepted() : failed to accept a connection: {}", error.message());
            }
            return;
        }

        Socket* pSocket = AddSocket(new Socket(std::move(socket)));
        pSocket->isConnected = true;

        asio::error_code optionError;
        pSocket->socket.set_option(asio::ip::tcp::no_delay(true), optionError);

        PushEvent(SocketEventType::Accepted, pSocket->id, SocketCloseReason::Remote);

        StartRead(pSocket);
        StartAccept();
    }

    void AsioSocketBackend::OnResolved(Socket* pSocket, const asio::error_code& error, const asio::ip::tcp::resolver::results_type& endpoints) {
        --pSocket->pendingOperations;

        if (pSocket->isClosed) {
            return;
        }

        if (error) {
            SR_WARN("AsioSocketBackend::OnResolved() : failed to resolve the address: {}", error.message());
            Fail(pSocket, SocketCloseReason::Refused);
            return;
        }

        ++pSocket->pendingOperations;
        asio::async_connect(pSocket->socket, endpoints, [this, pSocket](const asio::error_code& connectError, const asio::ip::tcp::endpoint&) {
            OnConnected(pSocket, connectError);
        });
    }

    void AsioSocketBackend::OnConnected(Socket* pSocket, const asio::error_code& error) {
        --pSocket->pendingOperations;

        if (pSocket->isClosed) {
            return;
        }

        if (error) {
            Fail(pSocket, SocketCloseReason::Refused);
            return;
        }

        pSocket->isConnected = true;

        asio::error_code optionError;
        pSocket->socket.set_option(asio::ip::tcp::no_delay(true), optionError);

        PushEvent(SocketEventType::Connected, pSocket->id, SocketCloseReason::Remote);

        StartRead(pSocket);
        StartWrite(pSocket);
    }

    void AsioSocketBackend::StartRead(Socket* pSocket) {
        ++pSocket->pendingOperations;

        pSocket->socket.async_read_some(asio::buffer(pSocket->readChunk), [this, pSocket](const asio::error_code& error, SizeType bytes) {
            OnRead(pSocket, error, bytes);
        });
    }

    void AsioSocketBackend::OnRead(Socket* pSocket, const asio::error_code& error, SizeType bytes) {
        --pSocket->pendingOperations;

        if (pSocket->isClosed) {
            return;
        }

        if (error) {
            const SocketCloseReason reason = GetReason(error);
            if (reason == SocketCloseReason::Error) {
                SR_WARN("AsioSocketBackend::OnRead() : socket {} failed: {}", pSocket->id, error.message());
            }

            Fail(pSocket, reason);
            return;
        }

        SocketEvent event;
        event.type = SocketEventType::Received;
        event.socket = pSocket->id;
        event.data.resize(bytes);
        memcpy(event.data.data(), pSocket->readChunk.data(), bytes);
        m_events.emplace_back(std::move(event));

        StartRead(pSocket);
    }

    void AsioSocketBackend::StartWrite(Socket* pSocket) {
        if (!pSocket->isConnected || pSocket->isWriting || pSocket->isClosed || pSocket->sendQueue.empty()) {
            return;
        }

        pSocket->sending.swap(pSocket->sendQueue);
        pSocket->isWriting = true;

        ++pSocket->pendingOperations;
        asio::async_write(pSocket->socket, asio::buffer(pSocket->sending.data(), pSocket->sending.size()),
            [this, pSocket](const asio::error_code& error, SizeType) {
                OnWrite(pSocket, error);
            }
        );
    }

    void AsioSocketBackend::OnWrite(Socket* pSocket, const asio::error_code& error) {
        --pSocket->pendingOperations;
        pSocket->isWriting = false;
        pSocket->sending.clear();

        if (pSocket->isClosed) {
            return;
        }

        if (error) {
            const SocketCloseReason reason = GetReason(error);
            if (reason == SocketCloseReason::Error) {
                SR_WARN("AsioSocketBackend::OnWrite() : socket {} failed: {}", pSocket->id, error.message());
            }

            Fail(pSocket, reason);
            return;
        }

        if (!pSocket->sendQueue.empty()) {
            StartWrite(pSocket);
            return;
        }

        if (pSocket->isShutdownRequested) {
            asio::error_code ignored;
            pSocket->socket.shutdown(asio::ip::tcp::socket::shutdown_send, ignored);
        }
    }

    void AsioSocketBackend::StartReceiveDatagram() {
        if (m_isReceivingDatagram || !m_datagramSocket.is_open()) {
            return;
        }

        m_isReceivingDatagram = true;

        m_datagramSocket.async_receive_from(asio::buffer(m_datagramBuffer), m_datagramSender, [this](const asio::error_code& error, SizeType bytes) {
            OnDatagramReceived(error, bytes);
        });
    }

    void AsioSocketBackend::OnDatagramReceived(const asio::error_code& error, SizeType bytes) {
        m_isReceivingDatagram = false;

        /// Windows сообщает в прием о недоступном порте получателя прошлых датаграмм (ICMP), а слишком длинная
        /// датаграмма обрезается - это ошибки одной датаграммы, а не сокета
        const bool isDatagramError = error == asio::error::connection_reset || error == asio::error::connection_refused ||
            error == asio::error::message_size;

        if (error && !isDatagramError) {
            /// Прием возобновляется в следующем Poll, иначе poll может зациклиться на ошибке
            if (error != asio::error::operation_aborted) {
                SR_WARN("AsioSocketBackend::OnDatagramReceived() : failed to receive a datagram: {}", error.message());
            }
            return;
        }

        if (!error && bytes > 0) {
            SocketEvent event;
            event.type = SocketEventType::Datagram;
            event.address = ToSocketAddress(m_datagramSender.address(), m_datagramSender.port());
            event.data.resize(bytes);
            memcpy(event.data.data(), m_datagramBuffer.data(), bytes);
            m_events.emplace_back(std::move(event));
        }

        StartReceiveDatagram();
    }

    void AsioSocketBackend::PushEvent(SocketEventType type, SocketId id, SocketCloseReason reason) {
        SocketEvent event;
        event.type = type;
        event.socket = id;
        event.reason = reason;
        m_events.emplace_back(std::move(event));
    }

    void AsioSocketBackend::Fail(Socket* pSocket, SocketCloseReason reason) {
        PushEvent(SocketEventType::Closed, pSocket->id, reason);
        CloseSocket(pSocket);
    }

    void AsioSocketBackend::CloseAll() {
        asio::error_code ignored;
        m_acceptor.close(ignored);
        m_datagramSocket.close(ignored);
        m_resolver.cancel();

        for (auto&& pSocket : m_sockets) {
            if (!pSocket->isClosed) {
                CloseSocket(pSocket);
            }
        }

        m_events.clear();
    }

    void AsioSocketBackend::CloseSocket(Socket* pSocket) {
        pSocket->isClosed = true;

        asio::error_code ignored;
        pSocket->socket.close(ignored);
    }

    SocketCloseReason AsioSocketBackend::GetReason(const asio::error_code& error) {
        if (error == asio::error::eof || error == asio::error::connection_reset || error == asio::error::connection_aborted) {
            return SocketCloseReason::Remote;
        }

        return SocketCloseReason::Error;
    }

    SocketAddress AsioSocketBackend::ToSocketAddress(const asio::ip::address& ip, uint16_t port) {
        SocketAddress address;
        address.port = port;

        /// IPv4 в IPv6-сокете (::ffff:a.b.c.d) - тот же адрес, что и у IPv4-сокета
        if (ip.is_v6() && ip.to_v6().is_v4_mapped()) {
            return ToSocketAddress(asio::ip::make_address_v4(asio::ip::v4_mapped, ip.to_v6()), port);
        }

        if (ip.is_v4()) {
            const auto bytes = ip.to_v4().to_bytes();
            memcpy(address.ip.data(), bytes.data(), bytes.size());
            address.ipSize = static_cast<uint8_t>(bytes.size());
        }
        else {
            const auto bytes = ip.to_v6().to_bytes();
            memcpy(address.ip.data(), bytes.data(), bytes.size());
            address.ipSize = static_cast<uint8_t>(bytes.size());
        }

        return address;
    }

    asio::ip::udp::endpoint AsioSocketBackend::ToEndpoint(const SocketAddress& address) {
        if (address.ipSize == 4) {
            asio::ip::address_v4::bytes_type bytes;
            memcpy(bytes.data(), address.ip.data(), bytes.size());
            return asio::ip::udp::endpoint(asio::ip::address_v4(bytes), address.port);
        }

        asio::ip::address_v6::bytes_type bytes;
        memcpy(bytes.data(), address.ip.data(), bytes.size());
        return asio::ip::udp::endpoint(asio::ip::address_v6(bytes), address.port);
    }
}
