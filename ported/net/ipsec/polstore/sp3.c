/*++

Module Name:

    sp3.c

Abstract:

    The function Service Pack 2 of Windows XP adds to polstore.dll: the mode
    the IPSec driver starts in while its policy is not loaded yet.

--*/

#include "precomp.h"

#define DRIVER_KEY L"SYSTEM\\CurrentControlSet\\Services\\IPSec"
#define DRIVER_MODE L"OperationMode"

#define LOCAL_POLICY_KEY \
    L"SOFTWARE\\Policies\\Microsoft\\Windows\\IPSec\\Policy\\Local"
#define PERSISTENT_POLICY_KEY \
    L"SOFTWARE\\Policies\\Microsoft\\Windows\\IPSec\\Policy\\Persistent"
#define DIRECTORY_POLICY_KEY \
    L"SOFTWARE\\Policies\\Microsoft\\Windows\\IPSec\\GPTIPSECPolicy"

#define ACTIVE_POLICY L"ActivePolicy"
#define DIRECTORY_POLICY_PATH L"DSIPSECPolicyPath"

//
// The store of the persistent policy, which Service Pack 2 adds.
//

#define PERSISTENT_PROVIDER 4

//
// The actions, and the mode in which the driver lets out only what answers
// to traffic of this machine.
//

#define ACTION_ASSIGN 1
#define ACTION_UNASSIGN 2

#define DRIVER_STATEFUL_MODE 3

static
DWORD
QueryValueExists(
    IN HKEY Root,
    IN LPCWSTR KeyName,
    IN LPCWSTR ValueName,
    OUT PBOOL Exists
    )

/*++

Routine Description:

    This routine tells whether a value is there. A key or value that is not
    is no error.

--*/

{
    DWORD Error;
    HKEY Key;

    Key = NULL;
    Error = RegOpenKeyExW(Root, KeyName, 0, KEY_ALL_ACCESS, &Key);
    if (Error == ERROR_SUCCESS) {
        Error = RegQueryValueExW(Key, ValueName, NULL, NULL, NULL, NULL);
        RegCloseKey(Key);
    }

    if ((Error != ERROR_SUCCESS) && (Error != ERROR_FILE_NOT_FOUND)) {
        return Error;
    }

    *Exists = (Error == ERROR_SUCCESS);
    return ERROR_SUCCESS;
}

DWORD
IPSecChooseDriverBootMode(
    IN HKEY Root,
    IN DWORD Store,
    IN DWORD Action
    )

/*++

Routine Description:

    This function sets the start mode of the IPSec driver when a policy is
    assigned, unless there is a mode already, and removes it when the last
    policy is taken away.

Arguments:

    Root - Supplies HKEY_LOCAL_MACHINE or that key of another machine.

    Store - Supplies the store whose policy changes: the registry, the
        directory or the persistent policy.

    Action - Supplies 1 for a policy assigned, 2 for one taken away.

Return Value:

    A Win32 error.

--*/

{
    BOOL Directory;
    DWORD Error;
    BOOL Exists;
    HKEY Key;
    BOOL Local;
    DWORD Mode;
    BOOL OtherPolicy;
    BOOL Persistent;

    Error = QueryValueExists(Root, LOCAL_POLICY_KEY, ACTIVE_POLICY, &Local);
    if (Error == ERROR_SUCCESS) {
        Error = QueryValueExists(Root,
                                 PERSISTENT_POLICY_KEY,
                                 ACTIVE_POLICY,
                                 &Persistent);
    }

    if (Error == ERROR_SUCCESS) {
        Error = QueryValueExists(Root,
                                 DIRECTORY_POLICY_KEY,
                                 DIRECTORY_POLICY_PATH,
                                 &Directory);
    }

    if (Error != ERROR_SUCCESS) {
        return Error;
    }

    //
    // The mode is the business of the first policy and of the last: another
    // store with a policy keeps it as it is.
    //

    switch (Store) {
    case IPSEC_REGISTRY_PROVIDER:
        OtherPolicy = Persistent || Directory;
        break;

    case IPSEC_DIRECTORY_PROVIDER:
        OtherPolicy = Persistent || Local;
        break;

    case PERSISTENT_PROVIDER:
        OtherPolicy = Directory || Local;
        break;

    default:
        OtherPolicy = FALSE;
        break;
    }

    if (OtherPolicy || ((Action != ACTION_ASSIGN) && (Action != ACTION_UNASSIGN))) {
        return ERROR_SUCCESS;
    }

    if (Action == ACTION_ASSIGN) {
        Error = QueryValueExists(Root, DRIVER_KEY, DRIVER_MODE, &Exists);
        if ((Error != ERROR_SUCCESS) || Exists) {
            return Error;
        }
    }

    Error = RegOpenKeyExW(Root, DRIVER_KEY, 0, KEY_ALL_ACCESS, &Key);
    if (Error == ERROR_SUCCESS) {
        if (Action == ACTION_ASSIGN) {
            Mode = DRIVER_STATEFUL_MODE;
            Error = RegSetValueExW(Key,
                                   DRIVER_MODE,
                                   0,
                                   REG_DWORD,
                                   (LPBYTE)&Mode,
                                   sizeof(Mode));

        } else {
            Error = RegDeleteValueW(Key, DRIVER_MODE);
        }

        RegCloseKey(Key);
    }

    if ((Action == ACTION_UNASSIGN) && (Error == ERROR_FILE_NOT_FOUND)) {
        Error = ERROR_SUCCESS;
    }

    return Error;
}
