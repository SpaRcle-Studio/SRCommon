//
// Created by Monika on 02.12.2026.
//

#include <Utils/Network/SocketBackend.h>

#ifdef SR_COMMON_ASIO
    #include <Utils/Network/Asio/AsioSocketBackend.h>
#endif

namespace SR_NETWORK_NS {
    ISocketBackend* ISocketBackend::Create() {
    #ifdef SR_COMMON_ASIO
        return new AsioSocketBackend();
    #else
        return nullptr;
    #endif
    }
}
