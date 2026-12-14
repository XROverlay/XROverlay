#include "notify/notify_notification_server.hpp"

#include <array>
#include <format>
#include <string_view>

#include <winsock2.h>
#include <ws2tcpip.h>

namespace notify {

namespace {

constexpr int kIMaxDatagram = 65507;
constexpr std::size_t kNMaxPerPoll = 32;

}

NotificationServer::NotificationServer(std::span<const unsigned short> spPorts, ErrorHandler fnOnError) : m_fnOnError(std::move(fnOnError))
{
    WSADATA objData{};
    if (WSAStartup(MAKEWORD(2, 2), &objData) != 0) {
        if (m_fnOnError) {
            m_fnOnError("WSAStartup failed: notifications disabled");
        }
        return;
    }
    m_bWsaStarted = true;

    for (const unsigned short uPort : spPorts) {
        const SOCKET sockS = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (sockS == INVALID_SOCKET) {
            continue;
        }
        BOOL bExclusive = TRUE;
        setsockopt(sockS, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, reinterpret_cast<const char*>(&bExclusive), sizeof(bExclusive));
        sockaddr_in objAddr{};
        objAddr.sin_family = AF_INET;
        objAddr.sin_port = htons(uPort);
        objAddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        u_long ulNonBlocking = 1;
        if (bind(sockS, reinterpret_cast<const sockaddr*>(&objAddr), sizeof(objAddr)) != 0 || ioctlsocket(sockS, FIONBIO, &ulNonBlocking) != 0) {
            if (m_fnOnError) {
                m_fnOnError(std::format("UDP port {} is in use: not listening there", uPort));
            }
            closesocket(sockS);
            continue;
        }
        int iLength = sizeof(objAddr);
        getsockname(sockS, reinterpret_cast<sockaddr*>(&objAddr), &iLength);
        m_vecListeners.push_back({static_cast<std::uintptr_t>(sockS), ntohs(objAddr.sin_port)});
    }
}

NotificationServer::~NotificationServer()
{
    for (const Listener& objL : m_vecListeners) {
        closesocket(static_cast<SOCKET>(objL.socket));
    }
    if (m_bWsaStarted) {
        WSACleanup();
    }
}

std::vector<unsigned short> NotificationServer::BoundPorts() const
{
    std::vector<unsigned short> vecPorts;
    for (const Listener& objL : m_vecListeners) {
        vecPorts.push_back(objL.port);
    }
    return vecPorts;
}

std::vector<Notification> NotificationServer::Poll()
{
    std::vector<Notification> vecOut;
    std::string strBuffer(kIMaxDatagram, '\0');
    for (const Listener& objL : m_vecListeners) {
        for (std::size_t nIndex = 0; nIndex < kNMaxPerPoll; ++nIndex) {
            const int iReceived = recv(static_cast<SOCKET>(objL.socket), strBuffer.data(), kIMaxDatagram, 0);
            if (iReceived == SOCKET_ERROR) {
                if (WSAGetLastError() == WSAEMSGSIZE && m_fnOnError) {
                    m_fnOnError("dropped an oversized notification datagram");
                    continue;
                }
                break;
            }
            DecodeResult objDecoded = Decode(std::string_view{strBuffer.data(), static_cast<std::size_t>(iReceived)});
            if (objDecoded.notification) {
                vecOut.push_back(std::move(*objDecoded.notification));
            } else if (m_fnOnError) {
                m_fnOnError(std::format("rejected notification on port {}: {}", objL.port, objDecoded.error));
            }
        }
    }
    return vecOut;
}

}
