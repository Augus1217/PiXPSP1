/*
 * sp3.h: what authz.dll has since Service Pack 2 and 3 (sp3.c): the sources of security events that programs install
 * and register, and the audit policy of one user. The declarations are Server 2003's authz.h, authzi.h and winnt.h
 * in what they say; they are not in the port's SDK headers, which stay SP1's.
 */
#ifndef _AUTHZ_SP3_H
#define _AUTHZ_SP3_H

typedef struct _TOKEN_AUDIT_POLICY_ELEMENT
{
    DWORD Category;
    DWORD PolicyMask;
} TOKEN_AUDIT_POLICY_ELEMENT, *PTOKEN_AUDIT_POLICY_ELEMENT;

typedef struct _TOKEN_AUDIT_POLICY
{
    DWORD                      PolicyCount;
    TOKEN_AUDIT_POLICY_ELEMENT Policy[ANYSIZE_ARRAY];
} TOKEN_AUDIT_POLICY, *PTOKEN_AUDIT_POLICY;

#define VALID_AUDIT_POLICY_BITS 0xF     // success include, exclude, failure include, exclude
#define VALID_TOKEN_AUDIT_POLICY_ELEMENT(P) (((P).PolicyMask & ~VALID_AUDIT_POLICY_BITS) == 0 && \
                                             (P).Category <= AuditCategoryAccountLogon)
#define PER_USER_AUDITING_POLICY_SIZE_BY_COUNT(C) \
    (sizeof(TOKEN_AUDIT_POLICY) + ((C) > ANYSIZE_ARRAY ? sizeof(TOKEN_AUDIT_POLICY_ELEMENT) * ((C) - ANYSIZE_ARRAY) : 0))
#ifndef POLICY_AUDIT_EVENT_TYPE_COUNT
#define POLICY_AUDIT_EVENT_TYPE_COUNT (AuditCategoryAccountLogon + 1)
#endif

#define AUTHZP_NUM_FIXED_HEADER_PARAMS  2
#define AUTHZP_INIT_PARAMS_SKIP_HEADER  0x2
#define AUTHZP_INIT_PARAMS_SOURCE_INFO  0x4
#define AUTHZP_INIT_PARAMS_SOURCE_DS    0x8

typedef struct _AUTHZ_REGISTRATION_OBJECT_TYPE_NAME_OFFSET
{
    PWSTR szObjectTypeName;
    DWORD dwOffset;
} AUTHZ_REGISTRATION_OBJECT_TYPE_NAME_OFFSET, *PAUTHZ_REGISTRATION_OBJECT_TYPE_NAME_OFFSET;

typedef struct _AUTHZ_SOURCE_SCHEMA_REGISTRATION
{
    DWORD dwFlags;
    PWSTR szEventSourceName;
    PWSTR szEventMessageFile;
    PWSTR szEventSourceXmlSchemaFile;
    PWSTR szEventAccessStringsFile;
    PWSTR szExecutableImagePath;
    PVOID pReserved;
    DWORD dwObjectTypeNameCount;
    AUTHZ_REGISTRATION_OBJECT_TYPE_NAME_OFFSET ObjectTypeNames[ANYSIZE_ARRAY];
} AUTHZ_SOURCE_SCHEMA_REGISTRATION, *PAUTHZ_SOURCE_SCHEMA_REGISTRATION;

DECLARE_HANDLE(AUTHZ_SECURITY_EVENT_PROVIDER_HANDLE);
typedef AUTHZ_SECURITY_EVENT_PROVIDER_HANDLE *PAUTHZ_SECURITY_EVENT_PROVIDER_HANDLE;

// the calls of lsarpc.idl; the lsarpc.h of the SDK that authz.dll is compiled with is SP1's
NTSTATUS LsarAdtRegisterSecurityEventSource(DWORD dwFlags, LPCWSTR szEventSourceName, PVOID *phSecuritySource);
NTSTATUS LsarAdtUnregisterSecurityEventSource(DWORD dwFlags, PVOID *phSecuritySource);
NTSTATUS LsarAdtReportSecurityEvent(DWORD dwFlags, PVOID hSource, DWORD dwAuditId, SID *pSid, PAUDIT_PARAMS pParams);

BOOL AuthzpConstructRegistryPolicyPerUserAuditing(PTOKEN_AUDIT_POLICY pPolicy, PULONGLONG pRegPolicy);
BOOL AuthzpConstructPolicyPerUserAuditing(ULONGLONG RawPolicy, PTOKEN_AUDIT_POLICY pTokenPolicy, PULONG TokenPolicyLength);
BOOL AuthzpInitializeAuditParamsV(DWORD dwFlags, PAUDIT_PARAMS pParams, PSID *ppUserSid, PCWSTR SubsystemName,
                                  USHORT AuditId, USHORT NumParams, va_list arglist);
BOOL AuthzReportSecurityEventFromParams(DWORD dwFlags, AUTHZ_SECURITY_EVENT_PROVIDER_HANDLE hEventProvider,
                                        DWORD dwAuditId, PSID pUserSid, PAUDIT_PARAMS pParams);

#endif
