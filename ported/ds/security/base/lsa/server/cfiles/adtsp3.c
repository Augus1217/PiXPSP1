/*++

Module Name:

    adtsp3.c

Abstract:

    The function Service Pack 2 of Windows XP adds to lsasrv.dll for its
    authentication packages: the audit of an account logon with the SID of the
    client.

--*/

#include <lsapch2.h>
#include "adtp.h"
#include "adtutil.h"

NTSTATUS
LsaIAuditAccountLogonEx(
    IN ULONG AuditId,
    IN BOOLEAN Successful,
    IN PUNICODE_STRING Source OPTIONAL,
    IN PUNICODE_STRING ClientName OPTIONAL,
    IN PUNICODE_STRING MappedName OPTIONAL,
    IN NTSTATUS LogonStatus,
    IN PSID ClientSid OPTIONAL
    )

/*++

Routine Description:

    This function writes the audit of a logon to an account of this machine
    or domain. Unlike LsaIAuditAccountLogon it names the client by its SID
    and takes names that are not well formed.

Arguments:

    AuditId - Supplies the number of the message.

    Successful - Supplies TRUE for a logon that succeeded.

    Source - Supplies the name of the package.

    ClientName - Supplies the name of the client.

    MappedName - Supplies the name of the account or of the workstation.

    LogonStatus - Supplies the status of the logon.

    ClientSid - Supplies the SID of the client. The system's stands for it
        when there is none.

Return Value:

    STATUS_SUCCESS. The audit is not written when the policy does not ask for
    it.

--*/

{
    UNICODE_STRING LocalClientName;
    UNICODE_STRING LocalMappedName;
    ULONG Needed;
    SE_ADT_PARAMETER_ARRAY Parameters;
    UNICODE_STRING SubsystemName;

    if (!LsapAdtEventsInformation.AuditingMode) {
        return STATUS_SUCCESS;
    }

    //
    // The policy of the machine decides. (Service Pack 2 asks the policy of
    // the user of the SID as well, which this LSA stores and does not apply.)
    //

    Needed = Successful ? POLICY_AUDIT_EVENT_SUCCESS : POLICY_AUDIT_EVENT_FAILURE;
    if (!(LsapAdtEventsInformation.EventAuditingOptions[AuditCategoryAccountLogon] & Needed)) {
        return STATUS_SUCCESS;
    }

    RtlZeroMemory(&Parameters, sizeof(Parameters));
    Parameters.CategoryId = SE_CATEGID_ACCOUNT_LOGON;
    Parameters.AuditId = AuditId;
    Parameters.Type = Successful ? EVENTLOG_AUDIT_SUCCESS : EVENTLOG_AUDIT_FAILURE;

    if (ClientSid == NULL) {
        ClientSid = LsapLocalSystemSid;
    }

    LsapSetParmTypeSid(Parameters, Parameters.ParameterCount, ClientSid);
    Parameters.ParameterCount += 1;

    RtlInitUnicodeString(&SubsystemName, L"Security");
    LsapSetParmTypeString(Parameters, Parameters.ParameterCount, &SubsystemName);
    Parameters.ParameterCount += 1;

    if (ARGUMENT_PRESENT(Source)) {
        LsapSetParmTypeString(Parameters, Parameters.ParameterCount, Source);
        Parameters.ParameterCount += 1;
    }

    //
    // The event log refuses a string with a null in it. The name in a logon
    // that failed, and the workstation in any, is what the client sent.
    //

    if (ARGUMENT_PRESENT(ClientName)) {
        LocalClientName = *ClientName;
        if (!Successful) {
            LocalClientName.Length =
                (USHORT)LsapSafeWcslen(LocalClientName.Buffer,
                                       LocalClientName.MaximumLength);
        }

        LsapSetParmTypeString(Parameters, Parameters.ParameterCount, &LocalClientName);
        Parameters.ParameterCount += 1;
    }

    if (ARGUMENT_PRESENT(MappedName)) {
        LocalMappedName = *MappedName;
        LocalMappedName.Length =
            (USHORT)LsapSafeWcslen(LocalMappedName.Buffer,
                                   LocalMappedName.MaximumLength);

        LsapSetParmTypeString(Parameters, Parameters.ParameterCount, &LocalMappedName);
        Parameters.ParameterCount += 1;
    }

    LsapSetParmTypeHexUlong(Parameters, Parameters.ParameterCount, LogonStatus);
    Parameters.ParameterCount += 1;

    LsapAdtWriteLog(&Parameters, 0);
    return STATUS_SUCCESS;
}
