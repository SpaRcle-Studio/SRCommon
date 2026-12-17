//
// Created by Monika on 07.09.2026.
//

#include <Utils/Network/IHTTPClient.h>
#include <Utils/Common/StringUtils.h>

#include <winhttp.h>

#pragma comment(lib, "winhttp.lib")

#ifdef DELETE
    #undef DELETE
#endif

namespace SR_NETWORK_NS {
    class WindowsHTTPClient : public IHTTPClient {
    public:
        WindowsHTTPClient();
        ~WindowsHTTPClient() override;

        bool Send(const HTTPRequest& request, HTTPResponse& response, HTTPDataCallback onData) override;

    private:
        HINTERNET m_session = nullptr;

    };

    SR_UTILS_NS::WideString UTF8ToWide(StringView string) {
        SR_UTILS_NS::WideString result;
        SR_UTILS_NS::StringUtils::Instance().ConvertToWideString(string.data(), static_cast<uint32_t>(string.size()), result);
        return result;
    }

    String WideToUTF8(const wchar_t* pString, SizeType size) {
        String result;
        SR_UTILS_NS::StringUtils::Instance().ConvertToUTF8(pString, static_cast<uint32_t>(size), result);
        return result;
    }

    LPCWSTR GetMethod(HTTPMethod method) {
        switch (method) {
            case HTTPMethod::GET: return L"GET";
            case HTTPMethod::POST: return L"POST";
            case HTTPMethod::PUT: return L"PUT";
            case HTTPMethod::PATCH: return L"PATCH";
            case HTTPMethod::DELETE: return L"DELETE";
            default:
                SRHalt("WindowsHTTPClient::GetMethod() : unknown method!");
                return nullptr;
        }
    }

    bool WindowsHTTPClient::Send(const HTTPRequest& request, HTTPResponse& response, HTTPDataCallback onData) {
        response = {};

        if (!m_session) {
            SR_ERROR("WindowsHTTPClient::Send() : session is not valid!");
            return false;
        }

        const SR_UTILS_NS::WideString url = UTF8ToWide(request.url);
        if (url.empty()) {
            SR_ERROR("WindowsHTTPClient::Send() : url is empty!");
            return false;
        }

        URL_COMPONENTS components{};
        components.dwStructSize = sizeof(components);

        components.dwHostNameLength = static_cast<DWORD>(-1);
        components.dwUrlPathLength = static_cast<DWORD>(-1);
        components.dwExtraInfoLength = static_cast<DWORD>(-1);

        if (!WinHttpCrackUrl(url.c_str(), static_cast<DWORD>(url.size()), 0, &components)) {
            const DWORD error = GetLastError();
            SR_ERROR("WindowsHTTPClient::Send() : WinHttpCrackUrl failed! Error: {}", static_cast<int>(error));
            return false;
        }

        /// WinHTTP всегда пишет wchar_t, но без UNICODE wininet.h объявляет URL_COMPONENTS с полями char*.
        auto&& pHostName = reinterpret_cast<const wchar_t*>(components.lpszHostName);
        auto&& pUrlPath = reinterpret_cast<const wchar_t*>(components.lpszUrlPath);
        auto&& pExtraInfo = reinterpret_cast<const wchar_t*>(components.lpszExtraInfo);

        const SR_UTILS_NS::WideString host(pHostName, components.dwHostNameLength);
        if (host.empty())
            return false;

        const LPCWSTR method = GetMethod(request.method);
        if (!method)
            return false;

        HINTERNET connection = WinHttpConnect(m_session, host.c_str(), components.nPort, 0);
        if (!connection)
            return false;

        const bool secure = components.nPort == INTERNET_DEFAULT_HTTPS_PORT;
        const DWORD flags = secure ? WINHTTP_FLAG_SECURE : 0;

        SR_UTILS_NS::WideString requestPath(pUrlPath, components.dwUrlPathLength);

        if (requestPath.empty())
            requestPath = L"/";

        requestPath.append(pExtraInfo, components.dwExtraInfoLength);

        HINTERNET handle = WinHttpOpenRequest(
            connection,
            method,
            requestPath.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            flags);

        if (!handle) {
            WinHttpCloseHandle(connection);
            return false;
        }

        bool success = true;

        do {
            /*
             * Headers
             */
            SR_UTILS_NS::WideString headers;

            for (const auto& [name, value] : request.headers) {
                const SR_UTILS_NS::WideString wideName = UTF8ToWide(name);
                const SR_UTILS_NS::WideString wideValue = UTF8ToWide(value);

                if (wideName.empty())
                    continue;

                headers += wideName;
                headers += L": ";
                headers += wideValue;
                headers += L"\r\n";
            }

            /* Request body */
            LPVOID body = nullptr;
            if (!request.body.empty()) {
                body = const_cast<std::byte*>( request.body.data());
            }

            const DWORD bodySize = static_cast<DWORD>(request.body.size());

            /* Send request */
            if (!WinHttpSendRequest(
                handle,
                headers.empty()
                ? WINHTTP_NO_ADDITIONAL_HEADERS
                : headers.c_str(),
                headers.empty()
                ? 0
                : static_cast<DWORD>(-1L),
                body,
                bodySize,
                bodySize,
                0))
            {
                SR_ERROR("WindowsHTTPClient::Send() : WinHttpSendRequest failed! Error: {}", static_cast<int>(GetLastError()));
                break;
            }

            /* Receive response */
            if (!WinHttpReceiveResponse(handle, nullptr)) {
                SR_ERROR("WindowsHTTPClient::Send() : WinHttpReceiveResponse failed! Error: {}", static_cast<int>(GetLastError()));
                break;
            }

            /* Status code */
            DWORD statusCode = 0;
            DWORD statusCodeSize = sizeof(statusCode);

            if (!WinHttpQueryHeaders(
                handle,
                WINHTTP_QUERY_STATUS_CODE |
                WINHTTP_QUERY_FLAG_NUMBER,
                WINHTTP_HEADER_NAME_BY_INDEX,
                &statusCode,
                &statusCodeSize,
                WINHTTP_NO_HEADER_INDEX))
            {
                break;
            }

            response.statusCode = static_cast<int>(statusCode);

            /*
             * Response headers.
             * Получаем весь блок заголовков.
             */
            DWORD headersSize = 0;

            WinHttpQueryHeaders(
                handle,
                WINHTTP_QUERY_RAW_HEADERS_CRLF,
                WINHTTP_HEADER_NAME_BY_INDEX,
                nullptr,
                &headersSize,
                WINHTTP_NO_HEADER_INDEX);

            if (GetLastError() == ERROR_INSUFFICIENT_BUFFER) {
                SR_UTILS_NS::WideString rawHeaders(headersSize / sizeof(wchar_t), L'\0');
                if (WinHttpQueryHeaders(
                    handle,
                    WINHTTP_QUERY_RAW_HEADERS_CRLF,
                    WINHTTP_HEADER_NAME_BY_INDEX,
                    rawHeaders.data(),
                    &headersSize,
                    WINHTTP_NO_HEADER_INDEX))
                {
                    // Убираем завершающий '\0'.
                    while (!rawHeaders.empty() && rawHeaders[rawHeaders.size() - 1] == L'\0') {
                        rawHeaders.resize(rawHeaders.size() - 1);
                    }

                    SizeType lineStart = 0;
                    bool isFirstLine = true;

                    while (lineStart < rawHeaders.size()) {
                        SizeType lineEnd = rawHeaders.find(L'\n', lineStart);

                        if (lineEnd == SR_UTILS_NS::WideString::npos) {
                            lineEnd = rawHeaders.size();
                        }

                        // Убираем \r из CRLF.
                        if (lineEnd > lineStart && rawHeaders[lineEnd - 1] == L'\r') {
                            --lineEnd;
                        }

                        if (lineEnd > lineStart) {
                            if (!isFirstLine) {
                                const SizeType separator = rawHeaders.find(L':', lineStart);
                                if (separator != SR_UTILS_NS::WideString::npos && separator > lineStart) {
                                    SizeType valueStart = separator + 1;

                                    while (valueStart < lineEnd && (rawHeaders[valueStart] == L' ' || rawHeaders[valueStart] == L'\t')) {
                                        ++valueStart;
                                    }

                                    String name = WideToUTF8(rawHeaders.data() + lineStart, separator - lineStart);
                                    String value = WideToUTF8(rawHeaders.data() + valueStart, lineEnd > valueStart ? lineEnd - valueStart : 0);

                                    response.headers.emplace_back(Pair<String, String>(std::move(name), std::move(value)));
                                }
                            }

                            isFirstLine = false;
                        }

                        lineStart = lineEnd + 1;
                    }
                }
            }

            /*
             * Response body.
             *
             * Не выделяем весь body целиком.
             * WinHTTP отдаёт данные чанками.
             */
            std::array<std::byte, 64 * 1024> buffer{};

            while (true) {
                DWORD available = 0;

                if (!WinHttpQueryDataAvailable( handle, &available)) {
                    success = false;
                    break;
                }

                if (available == 0) {
                    success = true;
                    break;
                }

                while (available > 0) {
                    const DWORD toRead = std::min<DWORD>(available, static_cast<DWORD>(buffer.size()));

                    DWORD read = 0;

                    if (!WinHttpReadData(handle, buffer.data(), toRead, &read)) {
                        success = false;
                        break;
                    }

                    if (read == 0)
                        break;

                    if (onData && !onData({buffer.data(), read})) {
                        // Callback запросил отмену.
                        success = false;
                        break;
                    }

                    available -= read;
                }

                if (!success)
                    break;
            }

        } while (false);

        WinHttpCloseHandle(handle);
        WinHttpCloseHandle(connection);

        return success;
    }

    WindowsHTTPClient::WindowsHTTPClient() {
        m_session = WinHttpOpen(
            L"SREngine",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);

        if (!m_session) {
            SR_ERROR("WindowsHTTPClient::WindowsHTTPClient() : failed to open session!");
            return;
        }

        // Таймауты в миллисекундах.
        WinHttpSetTimeouts(m_session,
            15000, // resolve
            15000, // connect
            15000, // send
            30000 // receive
        );
    }

    WindowsHTTPClient::~WindowsHTTPClient() {
        if (m_session) {
            WinHttpCloseHandle(m_session);
            m_session = nullptr;
        }
    }

    IHTTPClient* CreateHTTPClient() {
        return new WindowsHTTPClient();
    }
}