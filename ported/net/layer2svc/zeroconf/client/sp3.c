/*
 * sp3.c: functions wzcsapi exports from Service Pack 2 and 3 on that need nothing of the wireless service: four ask
 * the driver of an adapter, the fifth makes the key of a WPA network from its password.
 *
 * Written from what SP3's x86 code does. SP3 has more in this DLL (the profiles of wireless providers, the keys the
 * service keeps, the version of the service); those are about a service the port does not have.
 */
#include "precomp.h"
#include <oleauto.h>
#include <ntddndis.h>
#include <sha.h>

#define DEVICE_PREFIX           L"\\DEVICE\\"
#define GUID_CHARS              39              // with the braces and the end

#define KEY_ROUNDS              4096
#define KEY_BYTES               32
#define HMAC_BLOCK              64

/* The value of an OID of the adapter. S_FALSE: the driver gave nothing. */
static HRESULT QueryAdapter(const GUID *Adapter, NDIS_OID Oid, PVOID Value, ULONG Size)
{
    WCHAR Path[sizeof(DEVICE_PREFIX) / sizeof(WCHAR) + GUID_CHARS];
    UNICODE_STRING Name, Guid;
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK Io;
    NTSTATUS Status;
    HANDLE Device;
    PNDIS_STATISTICS_VALUE Answer;
    DWORD Bytes;
    HRESULT Result;

    ZeroMemory(Value, Size);

    Status = RtlStringFromGUID(Adapter, &Guid);
    if (!NT_SUCCESS(Status)) {
        return HRESULT_FROM_WIN32(RtlNtStatusToDosError(Status));
    }
    wcscpy(Path, DEVICE_PREFIX);
    wcscat(Path, Guid.Buffer);
    RtlFreeUnicodeString(&Guid);

    RtlInitUnicodeString(&Name, Path);
    InitializeObjectAttributes(&Attributes, &Name, OBJ_CASE_INSENSITIVE, NULL, NULL);
    Status = NtOpenFile(&Device, FILE_GENERIC_READ | FILE_GENERIC_WRITE, &Attributes, &Io,
                        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, FILE_SYNCHRONOUS_IO_NONALERT);
    if (!NT_SUCCESS(Status)) {
        return HRESULT_FROM_WIN32(RtlNtStatusToDosError(Status));
    }

    Answer = LocalAlloc(LPTR, sizeof(NDIS_STATISTICS_VALUE) + Size);
    if (Answer == NULL) {
        Result = E_OUTOFMEMORY;

    } else {
        if (!DeviceIoControl(Device, IOCTL_NDIS_QUERY_SELECTED_STATS, &Oid, sizeof(Oid), Answer,
                             sizeof(NDIS_STATISTICS_VALUE) + Size, &Bytes, NULL)) {
            Result = HRESULT_FROM_WIN32(GetLastError());

        } else if (Bytes == 0) {
            Result = S_FALSE;

        } else if (Answer->DataLength > Bytes || Answer->DataLength > Size) {
            Result = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);

        } else {
            CopyMemory(Value, Answer->Data, Answer->DataLength);
            Result = S_OK;
        }
        LocalFree(Answer);
    }

    CloseHandle(Device);
    return Result;
}

/* "Enabled" or "Disabled", for a program to show */
HRESULT WINAPI GetEncryptionForAdapter(GUID Adapter, BSTR *Text)
{
    NDIS_802_11_WEP_STATUS Encryption;
    HRESULT Result;

    if (Text == NULL) {
        return E_INVALIDARG;
    }

    Result = QueryAdapter(&Adapter, OID_802_11_WEP_STATUS, &Encryption, sizeof(Encryption));
    if (SUCCEEDED(Result)) {
        // 0 WEP, 4 TKIP, 6 AES are those with a key in use
        *Text = SysAllocString(((ULONG)Encryption == 0 || (ULONG)Encryption == 4 || (ULONG)Encryption == 6) ?
                               L"Enabled" : L"Disabled");
    }
    return Result;
}

HRESULT WINAPI GetModeForAdapter(GUID Adapter, BSTR *Text, DWORD *Mode)
{
    NDIS_802_11_NETWORK_INFRASTRUCTURE Value;
    HRESULT Result;

    Result = QueryAdapter(&Adapter, OID_802_11_INFRASTRUCTURE_MODE, &Value, sizeof(Value));
    if (FAILED(Result)) {
        return Result;
    }

    if (Text != NULL && (Value == Ndis802_11IBSS || Value == Ndis802_11Infrastructure)) {
        *Text = SysAllocString((Value == Ndis802_11IBSS) ? L"Peer-to-Peer" : L"Access Point");
        if (*Text == NULL) {
            return E_OUTOFMEMORY;
        }
    }
    if (Mode != NULL) {
        *Mode = Value;
    }
    return Result;
}

HRESULT WINAPI GetSSIDForAdapter(GUID Adapter, BSTR *Text)
{
    NDIS_802_11_SSID Ssid;
    WCHAR Name[sizeof(Ssid.Ssid) + 1];
    HRESULT Result;
    ULONG i;

    if (Text == NULL) {
        return E_INVALIDARG;
    }

    Result = QueryAdapter(&Adapter, OID_802_11_SSID, &Ssid, sizeof(Ssid));
    if (FAILED(Result)) {
        return Result;
    }
    if (Ssid.SsidLength <= 1) {
        return E_FAIL;
    }

    for (i = 0; i < Ssid.SsidLength && i < sizeof(Ssid.Ssid); i += 1) {
        Name[i] = Ssid.Ssid[i];
    }
    Name[i] = UNICODE_NULL;
    *Text = SysAllocString(Name);
    return Result;
}

/* 0 no signal to 5 excellent. (SP3 returns 5 as the number whatever the signal is: it takes the size of the answer
   for the answer. Its text is right, and here both are.) */
HRESULT WINAPI GetSignalStrengthForAdapter(GUID Adapter, DWORD *Level, BSTR *Text)
{
    static const WCHAR * const Words[] = { L"No Signal", L"Very Low", L"Low", L"Good", L"Very Good", L"Excellent" };
    static const LONG Limits[] = { -90, -81, -71, -67, -57 };
    NDIS_802_11_RSSI Signal;
    HRESULT Result;
    DWORD i;

    Result = QueryAdapter(&Adapter, OID_802_11_RSSI, &Signal, sizeof(Signal));
    if (FAILED(Result)) {
        return Result;
    }

    for (i = 0; i < sizeof(Limits) / sizeof(Limits[0]) && Signal >= Limits[i]; i += 1) {
        ;
    }
    if (Level != NULL) {
        *Level = i;
    }
    if (Text != NULL) {
        *Text = SysAllocString(Words[i]);
    }
    return Result;
}

/* HMAC-SHA1, the two hashes already begun with the key */
static VOID Hmac(const A_SHA_CTX *Inner, const A_SHA_CTX *Outer, const VOID *Data, ULONG Size, UCHAR *Hash)
{
    A_SHA_CTX Context = *Inner;

    A_SHAUpdate(&Context, (PUCHAR)Data, Size);
    A_SHAFinal(&Context, Hash);
    Context = *Outer;
    A_SHAUpdate(&Context, Hash, A_SHA_DIGEST_LEN);
    A_SHAFinal(&Context, Hash);
}

/* The key of a WPA network with a password (IEEE 802.11i, H.4): PBKDF2 with HMAC-SHA1 and the SSID as salt */
VOID WINAPI WZCPassword2Key(PWZC_WLAN_CONFIG Network, LPCSTR Password)
{
    UCHAR Pad[HMAC_BLOCK], Salt[sizeof(Network->Ssid.Ssid) + 4], Hash[A_SHA_DIGEST_LEN], Block[A_SHA_DIGEST_LEN];
    A_SHA_CTX Inner, Outer;
    ULONG Length, SaltLength, Done, Number, i, j;

    ZeroMemory(Pad, sizeof(Pad));
    Length = strlen(Password);
    if (Length > sizeof(Pad)) {
        A_SHAInit(&Inner);
        A_SHAUpdate(&Inner, (PUCHAR)Password, Length);
        A_SHAFinal(&Inner, Pad);
    } else {
        CopyMemory(Pad, Password, Length);
    }

    for (i = 0; i < sizeof(Pad); i += 1) {
        Pad[i] ^= 0x36;
    }
    A_SHAInit(&Inner);
    A_SHAUpdate(&Inner, Pad, sizeof(Pad));
    for (i = 0; i < sizeof(Pad); i += 1) {
        Pad[i] ^= 0x36 ^ 0x5C;
    }
    A_SHAInit(&Outer);
    A_SHAUpdate(&Outer, Pad, sizeof(Pad));

    SaltLength = min(Network->Ssid.SsidLength, sizeof(Network->Ssid.Ssid));
    CopyMemory(Salt, Network->Ssid.Ssid, SaltLength);
    ZeroMemory(Salt + SaltLength, 4);

    for (Done = 0, Number = 1; Done < KEY_BYTES; Done += Length, Number += 1) {
        Salt[SaltLength + 3] = (UCHAR)Number;
        Hmac(&Inner, &Outer, Salt, SaltLength + 4, Hash);
        CopyMemory(Block, Hash, sizeof(Block));
        for (i = 1; i < KEY_ROUNDS; i += 1) {
            Hmac(&Inner, &Outer, Hash, sizeof(Hash), Hash);
            for (j = 0; j < sizeof(Block); j += 1) {
                Block[j] ^= Hash[j];
            }
        }
        Length = min(sizeof(Block), KEY_BYTES - Done);
        CopyMemory(Network->KeyMaterial + Done, Block, Length);
    }
    Network->KeyLength = KEY_BYTES;

    SecureZeroMemory(Pad, sizeof(Pad));
    SecureZeroMemory(Block, sizeof(Block));
    SecureZeroMemory(&Inner, sizeof(Inner));
    SecureZeroMemory(&Outer, sizeof(Outer));
}
