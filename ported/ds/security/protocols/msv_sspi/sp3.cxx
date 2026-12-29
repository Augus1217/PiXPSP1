/*
 * sp3.cxx: two functions msv1_0 exports from Service Pack 2 and 3, for the LSA and Netlogon.
 *
 * MsvIsLocalhostAliases: whether a name is one of those the administrator lists as names of this computer
 * (Lsa\\MSV1_0, BackConnectionHostNames).
 * MsvValidateTarget: whether an NTLM version 2 answer was made for this computer and its domain.
 *
 * Written from what SP3's x86 code does. (There the list also lets NTLM connections of the computer to itself pass
 * the loopback check, which Service Pack 1 has not.)
 */
#include <global.h>
#include <crypt.h>
#include <logonmsv.h>

#define VALUE_NAME  L"BackConnectionHostNames"

typedef struct _HOST_ALIASES {
    ULONG Count;
    PUNICODE_STRING Names;      // and behind them the strings
} HOST_ALIASES, *PHOST_ALIASES;

static PHOST_ALIASES HostAliases;
static RTL_RESOURCE HostAliasesLock;

extern "C"
VOID
MsvInitializeLocalhostAliases(
    VOID
    )
{
    RtlInitializeResource(&HostAliasesLock);
}

//
// At the start, and when a value under MSV1_0 changed
//
extern "C"
VOID
MsvQueryLocalhostAliases(
    IN HKEY Key
    )
{
    PHOST_ALIASES New = NULL, Old;
    PWSTR List = NULL, p, End;
    DWORD Type, Size = 0;
    ULONG Count = 0;

    if (Key != NULL &&
        RegQueryValueExW(Key, VALUE_NAME, NULL, &Type, NULL, &Size) == ERROR_SUCCESS &&
        Type == REG_MULTI_SZ && Size > sizeof(WCHAR)) {

        //
        // Two nulls more than there are: the value may not end with them.
        //

        List = (PWSTR)NtLmAllocateLsaHeap(Size + 2 * sizeof(WCHAR));
        if (List == NULL) {
            return;
        }

        RtlZeroMemory(List, Size + 2 * sizeof(WCHAR));
        if (RegQueryValueExW(Key, VALUE_NAME, NULL, &Type, (PUCHAR)List, &Size) != ERROR_SUCCESS ||
            Type != REG_MULTI_SZ) {

            NtLmFreeLsaHeap(List);
            return;
        }

        for (p = List; *p != L'\0'; p += wcslen(p) + 1) {
            Count++;
        }
        End = p;

        if (Count != 0) {
            ULONG Names = sizeof(HOST_ALIASES) + Count * sizeof(UNICODE_STRING);
            ULONG Chars = (ULONG)((PUCHAR)End - (PUCHAR)List);

            New = (PHOST_ALIASES)NtLmAllocateLsaHeap(Names + Chars);
            if (New == NULL) {
                NtLmFreeLsaHeap(List);
                return;
            }

            New->Count = Count;
            New->Names = (PUNICODE_STRING)(New + 1);
            p = (PWSTR)((PUCHAR)New + Names);
            RtlCopyMemory(p, List, Chars);

            for (Count = 0; Count < New->Count; Count++) {
                RtlInitUnicodeString(&New->Names[Count], p);
                p += wcslen(p) + 1;
            }
        }

        NtLmFreeLsaHeap(List);
    }

    RtlAcquireResourceExclusive(&HostAliasesLock, TRUE);
    Old = HostAliases;
    HostAliases = New;
    RtlReleaseResource(&HostAliasesLock);

    if (Old != NULL) {
        NtLmFreeLsaHeap(Old);
    }
}

extern "C"
BOOL
MsvIsLocalhostAliases(
    IN PUNICODE_STRING Name
    )
{
    BOOL Found = FALSE;
    ULONG i;

    if (HostAliases == NULL) {
        return FALSE;
    }

    RtlAcquireResourceShared(&HostAliasesLock, TRUE);

    for (i = 0; HostAliases != NULL && i < HostAliases->Count; i++) {
        if (RtlEqualUnicodeString(Name, &HostAliases->Names[i], TRUE)) {
            Found = TRUE;
            break;
        }
    }

    RtlReleaseResource(&HostAliasesLock);
    return Found;
}

//
// A pair of the answer, with its value inside the length
//
static
BOOL
FindPair(
    IN PUCHAR Pairs,
    IN ULONG Length,
    IN MSV1_0_AVID AvId,
    OUT PUNICODE_STRING Value
    )
{
    MSV1_0_AV_PAIR Pair;

    while (Length >= sizeof(Pair)) {

        RtlCopyMemory(&Pair, Pairs, sizeof(Pair));
        Pairs += sizeof(Pair);
        Length -= sizeof(Pair);

        if (Pair.AvLen > Length) {
            break;
        }

        if (Pair.AvId == AvId) {
            Value->Buffer = (PWSTR)Pairs;
            Value->Length = Value->MaximumLength = Pair.AvLen;
            return TRUE;
        }

        if (Pair.AvId == MsvAvEOL) {
            break;
        }

        Pairs += Pair.AvLen;
        Length -= Pair.AvLen;
    }

    return FALSE;
}

extern "C"
NTSTATUS
MsvValidateTarget(
    IN PUNICODE_STRING ComputerName,
    IN NETLOGON_LOGON_INFO_CLASS LogonLevel,
    IN PNETLOGON_NETWORK_INFO Logon
    )
{
    UNICODE_STRING Target;
    PUCHAR Pairs;
    ULONG Length;
    BOOLEAN Equal;

    //
    // Only a network logon, not one for a subauthentication package, and only an
    // answer long enough to be of version 2
    //

    if (LogonLevel != NetlogonNetworkInformation ||
        (Logon->Identity.ParameterControl & MSV1_0_SUBAUTHENTICATION_DLL) != 0 ||
        Logon->NtChallengeResponse.Length < FIELD_OFFSET(MSV1_0_NTLM3_RESPONSE, Buffer)) {

        return STATUS_SUCCESS;
    }

    Pairs = (PUCHAR)Logon->NtChallengeResponse.Buffer + FIELD_OFFSET(MSV1_0_NTLM3_RESPONSE, Buffer);
    Length = Logon->NtChallengeResponse.Length - FIELD_OFFSET(MSV1_0_NTLM3_RESPONSE, Buffer);

    if (!FindPair(Pairs, Length, MsvAvNbComputerName, &Target)) {
        return STATUS_SUCCESS;
    }

    if (!RtlEqualUnicodeString(ComputerName, &Target, TRUE)) {
        return STATUS_LOGON_FAILURE;
    }

    if (!FindPair(Pairs, Length, MsvAvNbDomainName, &Target)) {
        return STATUS_SUCCESS;
    }

    RtlAcquireResourceShared(&NtLmGlobalCritSect, TRUE);
    Equal = RtlEqualDomainName(&NtLmGlobalUnicodePrimaryDomainNameString, &Target);
    RtlReleaseResource(&NtLmGlobalCritSect);

    return Equal ? STATUS_SUCCESS : STATUS_LOGON_FAILURE;
}
