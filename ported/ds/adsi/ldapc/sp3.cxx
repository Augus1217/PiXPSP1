/*
 * sp3.cxx: two functions adsldpc exports from Service Pack 2: they free a list of changes (the LDAPMod structures of
 * an LDAP modify call), each in memory of AllocADsMem. Written from what SP3's x86 code does.
 */
#include "ldapc.hxx"
#pragma hdrstop

typedef struct _LDAPMOD_OBJECT {
    LDAPModW Mod;               // the values are strings; the name of the attribute is not freed
    struct _LDAPMOD_OBJECT *Next;
} LDAPMOD_OBJECT, *PLDAPMOD_OBJECT;

typedef struct _LDAPMOD_LIST {
    PLDAPMOD_OBJECT First;
    PLDAPMOD_OBJECT Last;
    DWORD Count;
} LDAPMOD_LIST, *PLDAPMOD_LIST;

extern "C"
VOID
LdapTypeFreeLdapModObject(
    PLDAPMOD_OBJECT pObject
    )
{
    PWSTR *ppszValue;

    if (pObject == NULL) {
        return;
    }

    if (pObject->Mod.mod_vals.modv_strvals != NULL) {
        for (ppszValue = pObject->Mod.mod_vals.modv_strvals; *ppszValue != NULL; ppszValue++) {
            FreeADsMem(*ppszValue);
        }
        FreeADsMem(pObject->Mod.mod_vals.modv_strvals);
    }

    FreeADsMem(pObject);
}

extern "C"
VOID
LdapTypeFreeLdapModList(
    PLDAPMOD_LIST pList
    )
{
    PLDAPMOD_OBJECT pObject, pNext;

    if (pList == NULL) {
        return;
    }

    for (pObject = pList->First; pObject != NULL; pObject = pNext) {
        pNext = pObject->Next;
        LdapTypeFreeLdapModObject(pObject);
    }

    pList->First = NULL;
    pList->Last = NULL;
    pList->Count = 0;
}
