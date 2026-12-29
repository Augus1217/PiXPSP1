/*
 * adtext.h: sources of security events that programs register (adtext.c), which the LSA has since Server 2003 and
 * XP SP2. What of Server 2003's adtgenp.h and winnt.h this needs and XP's lack.
 */
#ifndef _ADTEXT_H
#define _ADTEXT_H

#ifndef AUTHZ_ALLOW_MULTIPLE_SOURCE_INSTANCES
#define AUTHZ_ALLOW_MULTIPLE_SOURCE_INSTANCES   0x1
#endif
#ifndef AUTHZ_AUDIT_INSTANCE_INFORMATION
#define AUTHZ_AUDIT_INSTANCE_INFORMATION        0x2
#endif

#define MAX_OBJECT_TYPES 32

// a source that is registered; its name is right behind it
typedef struct _LSAP_SECURITY_EVENT_SOURCE
{
    LIST_ENTRY List;
    DWORD      dwFlags;
    PWSTR      szEventSourceName;
    DWORD      dwProcessId;
    LUID       Identifier;
    LONG       dwRefCount;
} LSAP_SECURITY_EVENT_SOURCE, *PLSAP_SECURITY_EVENT_SOURCE;

NTSTATUS LsapAdtInitializeExtensibleAuditing();
NTSTATUS LsapAdtRegisterSecurityEventSource(DWORD dwFlags, PCWSTR szEventSourceName, SECURITY_SOURCE_HANDLE *phSource);
NTSTATUS LsapAdtUnregisterSecurityEventSource(DWORD dwFlags, SECURITY_SOURCE_HANDLE *phSource);
NTSTATUS LsapAdtRundownSecurityEventSource(DWORD dwFlags, DWORD dwCallerProcessId, SECURITY_SOURCE_HANDLE *phSource);
NTSTATUS LsapAdtReportSecurityEvent(DWORD dwFlags, PLSAP_SECURITY_EVENT_SOURCE pSource, DWORD dwAuditId, PSID pSid,
                                    PAUDIT_PARAMS pParams);

// adtgenp.c
NTSTATUS LsapAdtCheckAuditPrivilege(VOID);
NTSTATUS LsapAdtMapAuditParams(PAUDIT_PARAMS pAuditParams, PSE_ADT_PARAMETER_ARRAY pSeAuditParameters,
                               PUNICODE_STRING pString, PSE_ADT_OBJECT_TYPE *pObjectTypeList);

#endif
