/*
 * sp3.h: the wide address functions of Windows XP SP2 (GetAddrInfoW, GetNameInfoW, FreeAddrInfoW), as the SDK's
 * ws2tcpip.h declares them; the header of XP SP1 has the narrow ones alone.
 */
#ifndef _WS2_32_SP3_H_
#define _WS2_32_SP3_H_

//
// The domain of reverse IPv6 names, as Service Pack 3 has it (windns.h of
// Service Pack 1 still names ip6.int).
//

#ifndef DNS_IP6_REVERSE_DOMAIN_STRING_W
#define DNS_IP6_REVERSE_DOMAIN_STRING_W (L"ip6.arpa.")
#endif

//
// The other names of the narrow structure (Server 2003's header has them).
//

typedef ADDRINFO ADDRINFOA, *PADDRINFOA;

typedef struct addrinfoW
{
    int                 ai_flags;
    int                 ai_family;
    int                 ai_socktype;
    int                 ai_protocol;
    size_t              ai_addrlen;
    PWSTR               ai_canonname;
    struct sockaddr *   ai_addr;
    struct addrinfoW *  ai_next;
} ADDRINFOW, *PADDRINFOW;

WINSOCK_API_LINKAGE int WSAAPI GetAddrInfoW(PCWSTR pNodeName, PCWSTR pServiceName, const ADDRINFOW * pHints, PADDRINFOW * ppResult);
WINSOCK_API_LINKAGE int WSAAPI GetNameInfoW(const SOCKADDR * pSockaddr, socklen_t SockaddrLength, PWCHAR pNodeBuffer,
    DWORD NodeBufferSize, PWCHAR pServiceBuffer, DWORD ServiceBufferSize, INT Flags);
WINSOCK_API_LINKAGE void WSAAPI FreeAddrInfoW(PADDRINFOW pAddrInfo);

#endif
