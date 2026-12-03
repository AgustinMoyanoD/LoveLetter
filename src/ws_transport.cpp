#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <winhttp.h>

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "encoding.hpp"
#include "envelope_deserializer.hpp"
#include "envelope_serializer.hpp"
#include "ws_transport.hpp"

namespace {

struct ParsedWsUrl {
    bool useTls = false;
    std::wstring host;
    INTERNET_PORT port = 80;
    std::wstring path = L"/";
    bool valid = false;
};

ParsedWsUrl parseWsUrl(const std::string& rawUrl) {
    ParsedWsUrl res;
    std::string rest;
    if (rawUrl.rfind("wss://", 0) == 0) {
        res.useTls = true;
        res.port = INTERNET_DEFAULT_HTTPS_PORT;
        rest = rawUrl.substr(6);
    } else if (rawUrl.rfind("ws://", 0) == 0) {
        res.useTls = false;
        res.port = INTERNET_DEFAULT_HTTP_PORT;
        rest = rawUrl.substr(5);
    } else {
        return res;
    }

    const size_t slashPos = rest.find('/');
    const std::string hostPort = (slashPos == std::string::npos) ? rest : rest.substr(0, slashPos);
    const std::string basePath = (slashPos == std::string::npos) ? "/" : rest.substr(slashPos);

    const size_t colonPos = hostPort.rfind(':');
    std::string hostStr = hostPort;
    if (colonPos != std::string::npos) {
        hostStr = hostPort.substr(0, colonPos);
        try {
            const int parsedPort = std::stoi(hostPort.substr(colonPos + 1));
            if (parsedPort <= 0 || parsedPort > 65535) {
                return res;
            }
            res.port = static_cast<INTERNET_PORT>(parsedPort);
        } catch (...) {
            return res;
        }
    }

    if (hostStr.empty()) {
        return res;
    }

    res.host = encoding::utf8ToWide(hostStr);
    res.path = encoding::utf8ToWide(basePath);
    res.valid = true;
    return res;
}

} // namespace

struct WsTransport::Impl {
    HINTERNET hSession = nullptr;
    HINTERNET hConnect = nullptr;
    HINTERNET hWebSocket = nullptr;
    bool socketOpen = false;
    ParsedWsUrl parsed;
};

WsTransport::WsTransport(P2PSession& sessionRef)
    : impl(std::make_unique<Impl>()), session(sessionRef) {}

WsTransport::~WsTransport() {
    stop();
}

bool WsTransport::start(const std::string& wsUrl, EnvelopeCallback onEnvelopeReceived) {
    if (running.load()) {
        return true;
    }

    impl->parsed = parseWsUrl(wsUrl);
    if (!impl->parsed.valid) {
        return false;
    }

    serverUrl = wsUrl;
    on_envelope = std::move(onEnvelopeReceived);
    running.store(true);
    worker = std::thread(&WsTransport::workerLoop, this);
    return true;
}

void WsTransport::closeHandles() {
    std::lock_guard<std::mutex> lock(sendMutex);
    impl->socketOpen = false;
    if (impl->hWebSocket) {
        WinHttpWebSocketClose(impl->hWebSocket, WINHTTP_WEB_SOCKET_SUCCESS_CLOSE_STATUS, nullptr, 0);
        WinHttpCloseHandle(impl->hWebSocket);
        impl->hWebSocket = nullptr;
    }
    if (impl->hConnect) {
        WinHttpCloseHandle(impl->hConnect);
        impl->hConnect = nullptr;
    }
    if (impl->hSession) {
        WinHttpCloseHandle(impl->hSession);
        impl->hSession = nullptr;
    }
}

void WsTransport::stop() {
    if (!running.exchange(false)) {
        return;
    }
    closeHandles();
    if (worker.joinable()) {
        worker.join();
    }
}

bool WsTransport::sendEnvelope(const Envelope& env) {
    std::vector<uint8_t> bytes = envelope_serializer::serializeEnvelope(env);
    std::lock_guard<std::mutex> lock(sendMutex);
    if (!impl->socketOpen || !impl->hWebSocket || session.getState() != SessionState::Connected) {
        return false;
    }
    const DWORD err = WinHttpWebSocketSend(
        impl->hWebSocket,
        WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
        bytes.data(),
        static_cast<DWORD>(bytes.size())
    );
    return err == ERROR_SUCCESS;
}

bool WsTransport::isConnected() const {
    std::lock_guard<std::mutex> lock(sendMutex);
    return impl->socketOpen && session.getState() == SessionState::Connected;
}

bool WsTransport::connectAndRun() {
    HINTERNET hSess = WinHttpOpen(
        L"LoveLetter/1.0",
        WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0
    );
    if (!hSess) {
        return false;
    }

    HINTERNET hConn = WinHttpConnect(hSess, impl->parsed.host.c_str(), impl->parsed.port, 0);
    if (!hConn) {
        WinHttpCloseHandle(hSess);
        return false;
    }

    std::wstring pathWithRoom = impl->parsed.path;
    if (pathWithRoom.find(L'?') == std::wstring::npos) {
        pathWithRoom += L"?room=";
    } else {
        pathWithRoom += L"&room=";
    }
    pathWithRoom += encoding::utf8ToWide(session.getSessionCode());

    const DWORD flags = impl->parsed.useTls ? WINHTTP_FLAG_SECURE : 0;
    HINTERNET hReq = WinHttpOpenRequest(
        hConn,
        L"GET",
        pathWithRoom.c_str(),
        nullptr,
        WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,
        flags
    );
    if (!hReq) {
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSess);
        return false;
    }

    if (!WinHttpSetOption(hReq, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0)) {
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSess);
        return false;
    }

    if (!WinHttpSendRequest(hReq, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(hReq, nullptr)) {
        WinHttpCloseHandle(hReq);
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSess);
        return false;
    }

    HINTERNET hWs = WinHttpWebSocketCompleteUpgrade(hReq, 0);
    WinHttpCloseHandle(hReq);
    if (!hWs) {
        WinHttpCloseHandle(hConn);
        WinHttpCloseHandle(hSess);
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(sendMutex);
        impl->hSession = hSess;
        impl->hConnect = hConn;
        impl->hWebSocket = hWs;
        impl->socketOpen = true;
    }

    // Enviar handshake inicial al entrar a la sala
    {
        std::vector<uint8_t> handshake = session.buildHandshakePacket();
        std::lock_guard<std::mutex> lock(sendMutex);
        if (impl->socketOpen && impl->hWebSocket) {
            WinHttpWebSocketSend(
                impl->hWebSocket,
                WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                handshake.data(),
                static_cast<DWORD>(handshake.size())
            );
        }
    }

    std::vector<uint8_t> chunk(4096);
    std::vector<uint8_t> assembled;

    while (running.load()) {
        DWORD bytesRead = 0;
        WINHTTP_WEB_SOCKET_BUFFER_TYPE bufType = WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE;
        const DWORD err = WinHttpWebSocketReceive(
            hWs,
            chunk.data(),
            static_cast<DWORD>(chunk.size()),
            &bytesRead,
            &bufType
        );

        if (err != ERROR_SUCCESS || bufType == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE) {
            break;
        }

        if (bytesRead > 0) {
            assembled.insert(assembled.end(), chunk.begin(), chunk.begin() + bytesRead);
        }

        if (bufType == WINHTTP_WEB_SOCKET_BINARY_FRAGMENT_BUFFER_TYPE) {
            continue;
        }

        if (bufType == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE && !assembled.empty()) {
            const auto type = envelope_deserializer::peekPacketType(assembled);
            if (type == envelope_deserializer::PacketType::Pairing) {
                envelope_deserializer::PairingPacket pairing;
                if (envelope_deserializer::deserializePairing(assembled, pairing) &&
                    pairing.mailboxId != session.getLocalMailboxId()) {
                    const bool wasConnected = (session.getState() == SessionState::Connected);
                    if (session.handleIncomingHandshake(assembled) && !wasConnected) {
                        std::vector<uint8_t> reply = session.buildHandshakePacket();
                        std::lock_guard<std::mutex> lock(sendMutex);
                        if (impl->socketOpen && impl->hWebSocket) {
                            WinHttpWebSocketSend(
                                impl->hWebSocket,
                                WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE,
                                reply.data(),
                                static_cast<DWORD>(reply.size())
                            );
                        }
                    }
                }
            } else if (type == envelope_deserializer::PacketType::Envelope) {
                Envelope env;
                if (envelope_deserializer::deserializeEnvelope(assembled, env) && on_envelope) {
                    on_envelope(env);
                }
            }
        }
        assembled.clear();
    }

    closeHandles();
    return true;
}

void WsTransport::workerLoop() {
    while (running.load()) {
        connectAndRun();
        for (int i = 0; i < 20 && running.load(); ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }
}
