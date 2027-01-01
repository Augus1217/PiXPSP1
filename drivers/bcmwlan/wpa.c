/*++

Module Name:

    wpa.c

Abstract:

    The WPA2-PSK supplicant of the Raspberry Pi wireless miniport, for a chip
    whose firmware has none: the CYW43456 of a Raspberry Pi 400 answers the
    setting that turns the firmware's own on (sup_wpa) with "unsupported",
    and no firmware of that chip has it. The station then takes part in the
    key exchange itself:

      - the pairwise master key from the passphrase and the network's name
        (PBKDF2 with HMAC-SHA1, 4096 rounds, 256 bits);
      - the four messages of IEEE 802.11i: the access point's nonce (1), the
        station's nonce and its RSN element under a check value (2), the
        group key, wrapped (3), and the acknowledgement (4);
      - the two messages by which the access point changes the group key.

    The keys of a transient key are the key confirmation key (the check
    values, HMAC-SHA1 cut to 128 bits), the key encryption key (the AES key
    wrap of RFC 3394 around the group key) and the temporal key, which the
    chip gets. This is key descriptor version 2 (AES-CCMP); version 3, which
    a network with protected management frames as a requirement uses, is
    refused and named.

    Nothing here touches the adapter: the caller hands in a frame and gets
    the answer to send and the keys to give the chip (chip.c).

--*/

#include <ndis.h>
#include "wpa.h"

//
// SHA-1 (FIPS 180-1).
//

typedef struct _SHA1 {
    ULONG State[5];
    ULONG Count;                    // bytes so far
    UCHAR Block[64];
} SHA1;

#define ROL(Value, Bits) (((Value) << (Bits)) | ((Value) >> (32 - (Bits))))

static VOID
Sha1Block(
    IN OUT SHA1 *Sha,
    IN const UCHAR *Block
    )
{
    ULONG W[80];
    ULONG A = Sha->State[0];
    ULONG B = Sha->State[1];
    ULONG C = Sha->State[2];
    ULONG D = Sha->State[3];
    ULONG E = Sha->State[4];
    ULONG T;
    ULONG I;

    for (I = 0; I < 16; I += 1) {
        W[I] = ((ULONG)Block[4 * I] << 24) | ((ULONG)Block[4 * I + 1] << 16) | ((ULONG)Block[4 * I + 2] << 8) |
               Block[4 * I + 3];
    }

    for (I = 16; I < 80; I += 1) {
        T = W[I - 3] ^ W[I - 8] ^ W[I - 14] ^ W[I - 16];
        W[I] = ROL(T, 1);
    }

    for (I = 0; I < 80; I += 1) {
        if (I < 20) {
            T = ((B & C) | (~B & D)) + 0x5A827999;
        } else if (I < 40) {
            T = (B ^ C ^ D) + 0x6ED9EBA1;
        } else if (I < 60) {
            T = ((B & C) | (B & D) | (C & D)) + 0x8F1BBCDC;
        } else {
            T = (B ^ C ^ D) + 0xCA62C1D6;
        }

        T += ROL(A, 5) + E + W[I];
        E = D;
        D = C;
        C = ROL(B, 30);
        B = A;
        A = T;
    }

    Sha->State[0] += A;
    Sha->State[1] += B;
    Sha->State[2] += C;
    Sha->State[3] += D;
    Sha->State[4] += E;
}

static VOID
Sha1Start(
    OUT SHA1 *Sha
    )
{
    Sha->State[0] = 0x67452301;
    Sha->State[1] = 0xEFCDAB89;
    Sha->State[2] = 0x98BADCFE;
    Sha->State[3] = 0x10325476;
    Sha->State[4] = 0xC3D2E1F0;
    Sha->Count = 0;
}

static VOID
Sha1Add(
    IN OUT SHA1 *Sha,
    IN const UCHAR *Data,
    IN ULONG Length
    )
{
    ULONG Used = Sha->Count & 63;

    Sha->Count += Length;
    while (Length != 0) {
        ULONG Part = 64 - Used;

        if (Part > Length) {
            Part = Length;
        }

        NdisMoveMemory(Sha->Block + Used, (PVOID)Data, Part);
        Used += Part;
        Data += Part;
        Length -= Part;
        if (Used == 64) {
            Sha1Block(Sha, Sha->Block);
            Used = 0;
        }
    }
}

static VOID
Sha1End(
    IN OUT SHA1 *Sha,
    OUT UCHAR *Digest
    )
{
    static const UCHAR Pad[64] = { 0x80 };
    UCHAR Bits[8];
    ULONG Count = Sha->Count;
    ULONG I;

    Bits[0] = Bits[1] = Bits[2] = 0;
    Bits[3] = (UCHAR)(Count >> 29);
    Bits[4] = (UCHAR)(Count >> 21);
    Bits[5] = (UCHAR)(Count >> 13);
    Bits[6] = (UCHAR)(Count >> 5);
    Bits[7] = (UCHAR)(Count << 3);
    Sha1Add(Sha, Pad, ((Count & 63) < 56 ? 56 : 120) - (Count & 63));
    Sha1Add(Sha, Bits, 8);
    for (I = 0; I < 5; I += 1) {
        Digest[4 * I] = (UCHAR)(Sha->State[I] >> 24);
        Digest[4 * I + 1] = (UCHAR)(Sha->State[I] >> 16);
        Digest[4 * I + 2] = (UCHAR)(Sha->State[I] >> 8);
        Digest[4 * I + 3] = (UCHAR)Sha->State[I];
    }
}

//
// HMAC-SHA1 (RFC 2104) over up to three pieces. A key longer than a block is
// not met here (a passphrase has 63 characters at most).
//

static VOID
HmacSha1(
    IN const UCHAR *Key,
    IN ULONG KeyLength,
    IN const UCHAR *A,
    IN ULONG ALength,
    IN const UCHAR *B,
    IN ULONG BLength,
    IN const UCHAR *C,
    IN ULONG CLength,
    OUT UCHAR *Digest
    )
{
    SHA1 Sha;
    UCHAR Pad[64];
    ULONG I;

    if (KeyLength > 64) {
        KeyLength = 64;
    }

    for (I = 0; I < 64; I += 1) {
        Pad[I] = (UCHAR)((I < KeyLength ? Key[I] : 0) ^ 0x36);
    }

    Sha1Start(&Sha);
    Sha1Add(&Sha, Pad, 64);
    Sha1Add(&Sha, A, ALength);
    Sha1Add(&Sha, B, BLength);
    Sha1Add(&Sha, C, CLength);
    Sha1End(&Sha, Digest);
    for (I = 0; I < 64; I += 1) {
        Pad[I] ^= 0x36 ^ 0x5C;
    }

    Sha1Start(&Sha);
    Sha1Add(&Sha, Pad, 64);
    Sha1Add(&Sha, Digest, 20);
    Sha1End(&Sha, Digest);
}

VOID
WpaDigest(
    IN const UCHAR *Data,
    IN ULONG Length,
    OUT UCHAR *Digest
    )

/*++

Routine Description:

    This routine gives the SHA-1 of some bytes: the caller makes its nonce of
    what changes from start to start with it.

--*/

{
    SHA1 Sha;

    Sha1Start(&Sha);
    Sha1Add(&Sha, Data, Length);
    Sha1End(&Sha, Digest);
}

VOID
WpaPassphraseToKey(
    IN const UCHAR *Passphrase,
    IN ULONG PassphraseLength,
    IN const UCHAR *Ssid,
    IN ULONG SsidLength,
    OUT UCHAR *Key
    )

/*++

Routine Description:

    This routine makes the pairwise master key of a passphrase and a network
    name: PBKDF2 (RFC 2898) with HMAC-SHA1, 4096 rounds, 32 bytes.

--*/

{
    UCHAR Digest[20];
    UCHAR Sum[20];
    UCHAR Counter[4];
    ULONG Block;
    ULONG Round;
    ULONG I;

    for (Block = 1; Block <= 2; Block += 1) {
        Counter[0] = Counter[1] = Counter[2] = 0;
        Counter[3] = (UCHAR)Block;
        HmacSha1(Passphrase, PassphraseLength, Ssid, SsidLength, Counter, 4, NULL, 0, Digest);
        NdisMoveMemory(Sum, Digest, 20);
        for (Round = 1; Round < 4096; Round += 1) {
            HmacSha1(Passphrase, PassphraseLength, Digest, 20, NULL, 0, NULL, 0, Digest);
            for (I = 0; I < 20; I += 1) {
                Sum[I] ^= Digest[I];
            }
        }

        NdisMoveMemory(Key + (Block - 1) * 20, Sum, Block == 1 ? 20 : 12);
    }
}

//
// AES-128 decryption (FIPS 197), for the key wrap alone: the tables are made
// at the first use.
//

static UCHAR AesSbox[256];
static UCHAR AesInverse[256];
static BOOLEAN AesReady;

static UCHAR
AesTimes(
    IN UCHAR A,
    IN UCHAR B
    )
{
    UCHAR Product = 0;

    while (B != 0) {
        if ((B & 1) != 0) {
            Product ^= A;
        }

        A = (UCHAR)((A << 1) ^ ((A & 0x80) != 0 ? 0x1B : 0));
        B >>= 1;
    }

    return Product;
}

static VOID
AesTables(
    VOID
    )
{
    UCHAR P = 1;
    UCHAR Q = 1;
    UCHAR X;

    //
    // 3 generates the field: p runs through its powers, q through their
    // inverses; the S-box is the affine map of the inverse.
    //

    do {
        P = (UCHAR)(P ^ (P << 1) ^ ((P & 0x80) != 0 ? 0x1B : 0));
        Q ^= (UCHAR)(Q << 1);
        Q ^= (UCHAR)(Q << 2);
        Q ^= (UCHAR)(Q << 4);
        if ((Q & 0x80) != 0) {
            Q ^= 0x09;
        }

        X = (UCHAR)(Q ^ ((Q << 1) | (Q >> 7)) ^ ((Q << 2) | (Q >> 6)) ^ ((Q << 3) | (Q >> 5)) ^ ((Q << 4) | (Q >> 4)) ^
                    0x63);
        AesSbox[P] = X;
        AesInverse[X] = P;
    } while (P != 1);

    AesSbox[0] = 0x63;
    AesInverse[0x63] = 0;
    AesReady = TRUE;
}

static VOID
AesDecrypt(
    IN const UCHAR *Key,
    IN OUT UCHAR *Block
    )
{
    UCHAR Round[11][16];
    UCHAR T[4];
    UCHAR Rcon = 1;
    UCHAR S[16];
    ULONG I;
    ULONG R;

    if (!AesReady) {
        AesTables();
    }

    NdisMoveMemory(Round[0], (PVOID)Key, 16);
    for (R = 1; R <= 10; R += 1) {
        T[0] = (UCHAR)(AesSbox[Round[R - 1][13]] ^ Rcon);
        T[1] = AesSbox[Round[R - 1][14]];
        T[2] = AesSbox[Round[R - 1][15]];
        T[3] = AesSbox[Round[R - 1][12]];
        Rcon = (UCHAR)((Rcon << 1) ^ ((Rcon & 0x80) != 0 ? 0x1B : 0));
        for (I = 0; I < 16; I += 1) {
            Round[R][I] = (UCHAR)(Round[R - 1][I] ^ (I < 4 ? T[I] : Round[R][I - 4]));
        }
    }

    for (I = 0; I < 16; I += 1) {
        Block[I] ^= Round[10][I];
    }

    for (R = 10; R-- != 0; ) {

        //
        // The rows back (row r of the column-ordered state moves r places
        // to the right), the bytes back, the round key, and but for the
        // last round the columns back.
        //

        for (I = 0; I < 16; I += 1) {
            S[(I + 4 * (I & 3)) & 15] = AesInverse[Block[I]];
        }

        for (I = 0; I < 16; I += 1) {
            S[I] ^= Round[R][I];
        }

        if (R != 0) {
            for (I = 0; I < 16; I += 4) {
                Block[I] = (UCHAR)(AesTimes(S[I], 14) ^ AesTimes(S[I + 1], 11) ^ AesTimes(S[I + 2], 13) ^
                                   AesTimes(S[I + 3], 9));
                Block[I + 1] = (UCHAR)(AesTimes(S[I], 9) ^ AesTimes(S[I + 1], 14) ^ AesTimes(S[I + 2], 11) ^
                                       AesTimes(S[I + 3], 13));
                Block[I + 2] = (UCHAR)(AesTimes(S[I], 13) ^ AesTimes(S[I + 1], 9) ^ AesTimes(S[I + 2], 14) ^
                                       AesTimes(S[I + 3], 11));
                Block[I + 3] = (UCHAR)(AesTimes(S[I], 11) ^ AesTimes(S[I + 1], 13) ^ AesTimes(S[I + 2], 9) ^
                                       AesTimes(S[I + 3], 14));
            }
        } else {
            NdisMoveMemory(Block, S, 16);
        }
    }
}

static BOOLEAN
AesUnwrap(
    IN const UCHAR *Key,
    IN OUT UCHAR *Data,
    IN ULONG Length
    )

/*++

Routine Description:

    This routine takes the AES key wrap (RFC 3394) off Length bytes, in
    place: the plain text is the Length - 8 bytes from Data + 8 on.

Return Value:

    TRUE if the check value came out right (the key is the right one and the
    data was not changed).

--*/

{
    UCHAR A[8];
    UCHAR B[16];
    ULONG N;
    ULONG I;
    LONG J;
    ULONG T;

    if (Length < 24 || (Length & 7) != 0) {
        return FALSE;
    }

    N = Length / 8 - 1;
    NdisMoveMemory(A, Data, 8);
    for (J = 5; J >= 0; J -= 1) {
        for (I = N; I >= 1; I -= 1) {
            T = N * (ULONG)J + I;
            NdisMoveMemory(B, A, 8);
            B[7] ^= (UCHAR)T;
            B[6] ^= (UCHAR)(T >> 8);
            B[5] ^= (UCHAR)(T >> 16);
            NdisMoveMemory(B + 8, Data + 8 * I, 8);
            AesDecrypt(Key, B);
            NdisMoveMemory(A, B, 8);
            NdisMoveMemory(Data + 8 * I, B + 8, 8);
        }
    }

    for (I = 0; I < 8; I += 1) {
        if (A[I] != 0xA6) {
            return FALSE;
        }
    }

    return TRUE;
}

//
// The EAPOL-Key frame, from the version byte of IEEE 802.1X on.
//

#define KEY_TYPE            1       // the packet type: 3, a key
#define KEY_BODY_LENGTH     2
#define KEY_DESCRIPTOR      4       // 2: RSN
#define KEY_INFORMATION     5
#define KEY_LENGTH          7
#define KEY_REPLAY          9
#define KEY_NONCE           17
#define KEY_RSC             65
#define KEY_MIC             81
#define KEY_DATA_LENGTH     97
#define KEY_DATA            99

#define INFO_VERSION        0x0007
#define INFO_PAIRWISE       0x0008
#define INFO_INSTALL        0x0040
#define INFO_ACK            0x0080
#define INFO_MIC            0x0100
#define INFO_SECURE         0x0200
#define INFO_ENCRYPTED      0x1000

static VOID
WpaCheckValue(
    IN WPA_STATE *Wpa,
    IN OUT UCHAR *Frame,
    IN ULONG Length,
    OUT UCHAR *Value
    )
{
    UCHAR Digest[20];

    NdisZeroMemory(Frame + KEY_MIC, 16);
    HmacSha1(Wpa->Ptk, 16, Frame, Length, NULL, 0, NULL, 0, Digest);
    NdisMoveMemory(Value, Digest, 16);
}

static VOID
WpaReply(
    IN WPA_STATE *Wpa,
    IN const UCHAR *Request,
    IN ULONG Information,
    IN const UCHAR *Nonce OPTIONAL,
    IN const UCHAR *Data OPTIONAL,
    IN ULONG DataLength,
    OUT UCHAR *Out,
    OUT PULONG OutLength
    )
{
    UCHAR Value[16];
    ULONG Length = KEY_DATA + DataLength;

    NdisZeroMemory(Out, Length);
    Out[0] = Request[0];
    Out[KEY_TYPE] = 3;
    Out[KEY_BODY_LENGTH] = (UCHAR)((Length - 4) >> 8);
    Out[KEY_BODY_LENGTH + 1] = (UCHAR)(Length - 4);
    Out[KEY_DESCRIPTOR] = 2;
    Out[KEY_INFORMATION] = (UCHAR)(Information >> 8);
    Out[KEY_INFORMATION + 1] = (UCHAR)Information;
    NdisMoveMemory(Out + KEY_REPLAY, (PVOID)(Request + KEY_REPLAY), 8);
    if (Nonce != NULL) {
        NdisMoveMemory(Out + KEY_NONCE, (PVOID)Nonce, 32);
    }

    Out[KEY_DATA_LENGTH] = (UCHAR)(DataLength >> 8);
    Out[KEY_DATA_LENGTH + 1] = (UCHAR)DataLength;
    if (DataLength != 0) {
        NdisMoveMemory(Out + KEY_DATA, (PVOID)Data, DataLength);
    }

    WpaCheckValue(Wpa, Out, Length, Value);
    NdisMoveMemory(Out + KEY_MIC, Value, 16);
    *OutLength = Length;
}

static BOOLEAN
WpaGroupKey(
    IN OUT WPA_STATE *Wpa,
    IN const UCHAR *Frame,
    IN UCHAR *Data,
    IN ULONG Length,
    IN ULONG Information
    )

/*++

Routine Description:

    This routine finds the group key in the key data of message 3 or of a
    group message: unwraps the data, and looks through its elements for the
    key data encapsulation of the group key (DD, 00-0F-AC, type 1).

--*/

{
    ULONG At;
    ULONG Size;

    if ((Information & INFO_ENCRYPTED) != 0) {
        if (!AesUnwrap(Wpa->Ptk + 16, Data, Length)) {
            return FALSE;
        }

        Data += 8;
        Length -= 8;
    }

    for (At = 0; At + 2 <= Length; At += 2 + Size) {
        Size = Data[At + 1];
        if (Data[At] == 0xDD && Size == 0) {
            break;                              // the padding of the wrap
        }

        if (At + 2 + Size > Length) {
            break;
        }

        if (Data[At] == 0xDD && Size >= 6 + 5 && Size <= 6 + 32 && Data[At + 2] == 0x00 && Data[At + 3] == 0x0F &&
            Data[At + 4] == 0xAC && Data[At + 5] == 1) {
            Wpa->GroupIndex = Data[At + 6] & 3;
            Wpa->GroupLength = Size - 6;
            NdisMoveMemory(Wpa->GroupKey, Data + At + 8, Size - 6);
            NdisMoveMemory(Wpa->GroupRsc, (PVOID)(Frame + KEY_RSC), 8);
            return TRUE;
        }
    }

    return FALSE;
}

LONG
WpaInput(
    IN OUT WPA_STATE *Wpa,
    IN UCHAR *Frame,
    IN ULONG Length,
    OUT UCHAR *Out,
    OUT PULONG OutLength,
    OUT PCHAR *Why
    )

/*++

Routine Description:

    This routine takes an EAPOL frame of the access point and makes the
    station's answer.

Arguments:

    Wpa - Supplies the state: the master key, both addresses, the station's
        nonce and its RSN element. Receives the transient key and the group
        key.

    Frame - Supplies the frame from the version byte of 802.1X on. It is
        changed (its check value is cleared, its key data unwrapped).

    Length - Supplies its length.

    Out - Receives the answer, in the same form: WPA_REPLY_SIZE bytes.

    OutLength - Receives the answer's length.

    Why - Receives what was wrong with a frame that is refused.

Return Value:

    WPA_IGNORED: not a frame to answer. WPA_FAILED: refused (Why). WPA_SEND:
    send the answer (message 2). WPA_PAIRWISE: send the answer (message 4)
    and give the chip the temporal key and the group key. WPA_GROUP: send
    the answer and give the chip the group key.

--*/

{
    UCHAR Data[76];
    UCHAR Digest[20];
    UCHAR Theirs[16];
    UCHAR Value[16];
    ULONG Information;
    ULONG Total;
    ULONG DataLength;
    UCHAR Counter;
    LONG Order;
    ULONG I;

    *OutLength = 0;
    *Why = "";
    if (Length < KEY_DATA || Frame[KEY_TYPE] != 3) {
        return WPA_IGNORED;
    }

    Total = 4 + (((ULONG)Frame[KEY_BODY_LENGTH] << 8) | Frame[KEY_BODY_LENGTH + 1]);
    DataLength = ((ULONG)Frame[KEY_DATA_LENGTH] << 8) | Frame[KEY_DATA_LENGTH + 1];
    if (Total > Length || Total < KEY_DATA || DataLength > Total - KEY_DATA) {
        return WPA_IGNORED;
    }

    if (Frame[KEY_DESCRIPTOR] != 2) {
        *Why = "a key frame of WPA (version 1), not of WPA2";
        return WPA_FAILED;
    }

    Information = ((ULONG)Frame[KEY_INFORMATION] << 8) | Frame[KEY_INFORMATION + 1];
    if ((Information & INFO_ACK) == 0) {
        return WPA_IGNORED;
    }

    if ((Information & INFO_VERSION) != 2) {
        *Why = "the network's key exchange is not the one of WPA2 with AES (protected management frames required, "
               "or TKIP)";
        return WPA_FAILED;
    }

    //
    // A frame older than the last one answered is a replay.
    //

    if (Wpa->ReplaySeen) {
        Order = 0;
        for (I = 0; I < 8 && Order == 0; I += 1) {
            Order = (LONG)Frame[KEY_REPLAY + I] - (LONG)Wpa->Replay[I];
        }

        if (Order < 0) {
            return WPA_IGNORED;
        }
    }

    if ((Information & INFO_PAIRWISE) != 0 && (Information & INFO_MIC) == 0) {

        //
        // Message 1: the access point's nonce. The transient key is the
        // first 48 bytes of PRF(master key, "Pairwise key expansion", the
        // lower address, the higher, the lower nonce, the higher).
        //

        static const UCHAR Label[] = "Pairwise key expansion";  // (with its closing zero)
        BOOLEAN StationFirst = FALSE;

        NdisMoveMemory(Wpa->ApNonce, Frame + KEY_NONCE, 32);
        for (I = 0; I < 6; I += 1) {
            if (Wpa->Station[I] != Wpa->AccessPoint[I]) {
                StationFirst = (BOOLEAN)(Wpa->Station[I] < Wpa->AccessPoint[I]);
                break;
            }
        }

        NdisMoveMemory(Data, StationFirst ? Wpa->Station : Wpa->AccessPoint, 6);
        NdisMoveMemory(Data + 6, StationFirst ? Wpa->AccessPoint : Wpa->Station, 6);
        StationFirst = FALSE;
        for (I = 0; I < 32; I += 1) {
            if (Wpa->StationNonce[I] != Wpa->ApNonce[I]) {
                StationFirst = (BOOLEAN)(Wpa->StationNonce[I] < Wpa->ApNonce[I]);
                break;
            }
        }

        NdisMoveMemory(Data + 12, StationFirst ? Wpa->StationNonce : Wpa->ApNonce, 32);
        NdisMoveMemory(Data + 44, StationFirst ? Wpa->ApNonce : Wpa->StationNonce, 32);
        for (Counter = 0; Counter < 3; Counter += 1) {
            HmacSha1(Wpa->Pmk, 32, Label, sizeof(Label), Data, 76, &Counter, 1, Digest);
            NdisMoveMemory(Wpa->Ptk + 20 * Counter, Digest, Counter < 2 ? 20 : 8);
        }

        Wpa->PtkValid = TRUE;
        NdisMoveMemory(Wpa->Replay, Frame + KEY_REPLAY, 8);
        Wpa->ReplaySeen = TRUE;
        WpaReply(Wpa, Frame, 2 | INFO_PAIRWISE | INFO_MIC, Wpa->StationNonce, Wpa->Element, Wpa->ElementLength, Out,
                 OutLength);
        return WPA_SEND;
    }

    if ((Information & INFO_MIC) == 0 || !Wpa->PtkValid) {
        return WPA_IGNORED;
    }

    //
    // Message 3, or a group message: under the check value of the key
    // confirmation key, which only the two that know the passphrase have.
    //

    NdisMoveMemory(Theirs, Frame + KEY_MIC, 16);
    WpaCheckValue(Wpa, Frame, Total, Value);
    if (NdisEqualMemory(Theirs, Value, 16) == 0) {
        *Why = "a key frame with a wrong check value";
        return WPA_FAILED;
    }

    if ((Information & INFO_PAIRWISE) != 0) {
        if (NdisEqualMemory(Frame + KEY_NONCE, Wpa->ApNonce, 32) == 0) {
            *Why = "message 3 with another nonce than message 1";
            return WPA_FAILED;
        }

        if (!WpaGroupKey(Wpa, Frame, Frame + KEY_DATA, DataLength, Information)) {
            *Why = "no group key in message 3";
            return WPA_FAILED;
        }

        NdisMoveMemory(Wpa->Replay, Frame + KEY_REPLAY, 8);
        WpaReply(Wpa, Frame, 2 | INFO_PAIRWISE | INFO_MIC | INFO_SECURE, NULL, NULL, 0, Out, OutLength);
        return WPA_PAIRWISE;
    }

    if (!WpaGroupKey(Wpa, Frame, Frame + KEY_DATA, DataLength, Information)) {
        *Why = "no group key in the group message";
        return WPA_FAILED;
    }

    NdisMoveMemory(Wpa->Replay, Frame + KEY_REPLAY, 8);
    WpaReply(Wpa, Frame, 2 | INFO_MIC | INFO_SECURE, NULL, NULL, 0, Out, OutLength);
    return WPA_GROUP;
}

BOOLEAN
WpaSelfTest(
    VOID
    )

/*++

Routine Description:

    This routine checks the three pieces against their published values: the
    key of a passphrase (IEEE 802.11i, H.4.3: "password" and "IEEE"), HMAC-SHA1
    (RFC 2202, case 2) and the key unwrap (RFC 3394, 4.1).

--*/

{
    static const UCHAR Key1[32] = {
        0xF4, 0x2C, 0x6F, 0xC5, 0x2D, 0xF0, 0xEB, 0xEF, 0x9E, 0xBB, 0x4B, 0x90, 0xB3, 0x8A, 0x5F, 0x90,
        0x2E, 0x83, 0xFE, 0x1B, 0x13, 0x5A, 0x70, 0xE2, 0x3A, 0xED, 0x76, 0x2E, 0x97, 0x10, 0xA1, 0x2E };
    static const UCHAR Mac2[20] = {
        0xEF, 0xFC, 0xDF, 0x6A, 0xE5, 0xEB, 0x2F, 0xA2, 0xD2, 0x74, 0x16, 0xD5, 0xF1, 0x84, 0xDF, 0x9C,
        0x25, 0x9A, 0x7C, 0x79 };
    static const UCHAR Kek[16] = {
        0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F };
    static const UCHAR Wrapped[24] = {
        0x1F, 0xA6, 0x8B, 0x0A, 0x81, 0x12, 0xB4, 0x47, 0xAE, 0xF3, 0x4B, 0xD8, 0xFB, 0x5A, 0x7B, 0x82,
        0x9D, 0x3E, 0x86, 0x23, 0x71, 0xD2, 0xCF, 0xE5 };
    UCHAR Work[32];
    ULONG I;

    WpaPassphraseToKey((const UCHAR *)"password", 8, (const UCHAR *)"IEEE", 4, Work);
    if (NdisEqualMemory(Work, Key1, 32) == 0) {
        return FALSE;
    }

    HmacSha1((const UCHAR *)"Jefe", 4, (const UCHAR *)"what do ya want for nothing?", 28, NULL, 0, NULL, 0, Work);
    if (NdisEqualMemory(Work, Mac2, 20) == 0) {
        return FALSE;
    }

    NdisMoveMemory(Work, (PVOID)Wrapped, 24);
    if (!AesUnwrap(Kek, Work, 24)) {
        return FALSE;
    }

    for (I = 0; I < 16; I += 1) {
        if (Work[8 + I] != (UCHAR)(I * 0x11)) {
            return FALSE;
        }
    }

    return TRUE;
}
