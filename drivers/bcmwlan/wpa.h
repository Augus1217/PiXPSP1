/*++

Module Name:

    wpa.h

Abstract:

    The WPA2-PSK supplicant of the Raspberry Pi wireless miniport (wpa.c).

--*/

#ifndef _WPA_
#define _WPA_

#define WPA_REPLY_SIZE      160     // an answer: the key frame and the station's RSN element

#define WPA_FAILED          (-1)
#define WPA_IGNORED         0
#define WPA_SEND            1
#define WPA_PAIRWISE        2
#define WPA_GROUP           3

typedef struct _WPA_STATE {

    //
    // What the caller gives: the master key, the two addresses, the
    // station's nonce (new for every association) and its RSN element, as it
    // was sent with the association request.
    //

    UCHAR Pmk[32];
    UCHAR Station[6];
    UCHAR AccessPoint[6];
    UCHAR StationNonce[32];
    UCHAR Element[40];
    ULONG ElementLength;

    //
    // What the exchange makes: the transient key (confirmation key,
    // encryption key, temporal key: 16 bytes each) and the group key with
    // its index and its receive sequence counter.
    //

    UCHAR ApNonce[32];
    UCHAR Ptk[48];
    BOOLEAN PtkValid;
    UCHAR Replay[8];
    BOOLEAN ReplaySeen;
    UCHAR GroupKey[32];
    ULONG GroupLength;
    ULONG GroupIndex;
    UCHAR GroupRsc[8];
} WPA_STATE;

VOID
WpaDigest(
    IN const UCHAR *Data,
    IN ULONG Length,
    OUT UCHAR *Digest
    );

VOID
WpaPassphraseToKey(
    IN const UCHAR *Passphrase,
    IN ULONG PassphraseLength,
    IN const UCHAR *Ssid,
    IN ULONG SsidLength,
    OUT UCHAR *Key
    );

LONG
WpaInput(
    IN OUT WPA_STATE *Wpa,
    IN UCHAR *Frame,
    IN ULONG Length,
    OUT UCHAR *Out,
    OUT PULONG OutLength,
    OUT PCHAR *Why
    );

BOOLEAN
WpaSelfTest(
    VOID
    );

#endif
