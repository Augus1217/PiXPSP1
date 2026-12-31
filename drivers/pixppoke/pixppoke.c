/*++

Module Name:

    pixppoke.c

Abstract:

    A tool for bringing up a device from the running system: it reads and
    writes device registers by their physical addresses as a script says,
    and never stays loaded (its start "fails").

        sc create pixppoke type= kernel binPath= ...\pixppoke.sys
        reg add HKLM\SYSTEM\CurrentControlSet\Services\pixppoke /v Script /d "..."
        sc start pixppoke

    The script is steps divided by semicolons, all numbers hexadecimal:

        r ADDRESS COUNT     read COUNT words of 32 bits from ADDRESS
        w ADDRESS VALUE     write VALUE to ADDRESS
        m ADDRESS MASK VALUE   the word at ADDRESS with the bits of MASK
                            set to VALUE
        d MILLISECONDS      wait

    What it read is in \SystemRoot\pixppoke.txt, eight words to a line. A
    wrong address stops the system: it is a tool for a test machine, and
    is on no card.

--*/

#include <ntddk.h>
#include <stdio.h>

#define POKE_PAGES 16

typedef struct _POKE_PAGE {
    ULONGLONG Physical;
    PUCHAR Virtual;
} POKE_PAGE;

static POKE_PAGE Pages[POKE_PAGES];
static ULONG PageCount;
static HANDLE Output;

static volatile ULONG *
Register(
    IN ULONGLONG Address
    )
{
    PHYSICAL_ADDRESS Physical;
    ULONGLONG Page = Address & ~(ULONGLONG)(PAGE_SIZE - 1);
    ULONG Index;

    for (Index = 0; Index < PageCount; Index += 1) {
        if (Pages[Index].Physical == Page) {
            return (volatile ULONG *)(Pages[Index].Virtual + (ULONG)(Address & (PAGE_SIZE - 1)));
        }
    }

    if (PageCount == POKE_PAGES) {
        PageCount -= 1;
        MmUnmapIoSpace(Pages[PageCount].Virtual, PAGE_SIZE);
    }

    Physical.QuadPart = (LONGLONG)Page;
    Pages[PageCount].Virtual = MmMapIoSpace(Physical, PAGE_SIZE, MmNonCached);
    if (Pages[PageCount].Virtual == NULL) {
        return NULL;
    }

    Pages[PageCount].Physical = Page;
    PageCount += 1;
    return (volatile ULONG *)(Pages[PageCount - 1].Virtual + (ULONG)(Address & (PAGE_SIZE - 1)));
}

static VOID
Print(
    IN PCHAR Text
    )
{
    IO_STATUS_BLOCK Io;

    if (Output != NULL) {
        ZwWriteFile(Output, NULL, NULL, NULL, &Io, Text, (ULONG)strlen(Text), NULL, NULL);
    }
}

static BOOLEAN
Number(
    IN OUT PWCHAR *Text,
    OUT PULONGLONG Value
    )
{
    PWCHAR At = *Text;
    ULONGLONG Result = 0;
    ULONG Digits = 0;

    while (*At == L' ') {
        At += 1;
    }

    for (;;) {
        WCHAR Digit = *At;

        if (Digit >= L'0' && Digit <= L'9') {
            Result = (Result << 4) | (ULONG)(Digit - L'0');
        } else if (Digit >= L'a' && Digit <= L'f') {
            Result = (Result << 4) | (ULONG)(Digit - L'a' + 10);
        } else if (Digit >= L'A' && Digit <= L'F') {
            Result = (Result << 4) | (ULONG)(Digit - L'A' + 10);
        } else {
            break;
        }

        At += 1;
        Digits += 1;
    }

    *Text = At;
    *Value = Result;
    return (BOOLEAN)(Digits != 0);
}

NTSTATUS
DriverEntry(
    IN PDRIVER_OBJECT DriverObject,
    IN PUNICODE_STRING RegistryPath
    )
{
    RTL_QUERY_REGISTRY_TABLE Table[2];
    UNICODE_STRING Script;
    UNICODE_STRING Name;
    OBJECT_ATTRIBUTES Attributes;
    IO_STATUS_BLOCK Io;
    LARGE_INTEGER Wait;
    PWCHAR At;
    CHAR Line[128];
    ULONGLONG Address;
    ULONGLONG Count;
    ULONGLONG Value;
    volatile ULONG *Word;
    ULONG Index;
    NTSTATUS Status;

    UNREFERENCED_PARAMETER(DriverObject);

    Script.Length = 0;
    Script.MaximumLength = 0x8000;
    Script.Buffer = ExAllocatePoolWithTag(PagedPool, Script.MaximumLength, 'ekoP');
    if (Script.Buffer == NULL) {
        return STATUS_INSUFFICIENT_RESOURCES;
    }

    RtlZeroMemory(Script.Buffer, Script.MaximumLength);
    RtlZeroMemory(Table, sizeof(Table));
    Table[0].Flags = RTL_QUERY_REGISTRY_DIRECT | RTL_QUERY_REGISTRY_REQUIRED;
    Table[0].Name = L"Script";
    Table[0].EntryContext = &Script;
    Status = RtlQueryRegistryValues(RTL_REGISTRY_ABSOLUTE, RegistryPath->Buffer, Table, NULL, NULL);
    if (!NT_SUCCESS(Status)) {
        ExFreePool(Script.Buffer);
        return Status;
    }

    RtlInitUnicodeString(&Name, L"\\SystemRoot\\pixppoke.txt");
    InitializeObjectAttributes(&Attributes, &Name, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    Status = ZwCreateFile(&Output, GENERIC_WRITE | SYNCHRONIZE, &Attributes, &Io, NULL, FILE_ATTRIBUTE_NORMAL, 0,
                          FILE_OVERWRITE_IF, FILE_SYNCHRONOUS_IO_NONALERT, NULL, 0);
    if (!NT_SUCCESS(Status)) {
        Output = NULL;
    }

    At = Script.Buffer;
    while (*At != 0) {
        WCHAR Step;

        while (*At == L' ' || *At == L';') {
            At += 1;
        }

        Step = *At;
        if (Step == 0) {
            break;
        }

        At += 1;
        if (Step == L'r' && Number(&At, &Address) && Number(&At, &Count)) {
            for (Index = 0; Index < (ULONG)Count; Index += 1) {
                Word = Register(Address + Index * 4);
                if (Word == NULL) {
                    Print("\r\n(not mapped)");
                    break;
                }

                if ((Index & 7) == 0) {
                    sprintf(Line, "%s%I64x:", Index == 0 ? "" : "\r\n", Address + Index * 4);
                    Print(Line);
                }

                sprintf(Line, " %08lx", READ_REGISTER_ULONG((PULONG)Word));
                Print(Line);
            }

            Print("\r\n");

        } else if (Step == L'w' && Number(&At, &Address) && Number(&At, &Value)) {
            Word = Register(Address);
            if (Word != NULL) {
                WRITE_REGISTER_ULONG((PULONG)Word, (ULONG)Value);
            }

            sprintf(Line, "w %I64x %08lx%s\r\n", Address, (ULONG)Value, Word == NULL ? " (not mapped)" : "");
            Print(Line);

        } else if (Step == L'm' && Number(&At, &Address) && Number(&At, &Count) && Number(&At, &Value)) {
            Word = Register(Address);
            if (Word != NULL) {
                ULONG Old = READ_REGISTER_ULONG((PULONG)Word);

                WRITE_REGISTER_ULONG((PULONG)Word, (Old & ~(ULONG)Count) | ((ULONG)Value & (ULONG)Count));
                sprintf(Line, "m %I64x %08lx -> %08lx\r\n", Address, Old,
                        (Old & ~(ULONG)Count) | ((ULONG)Value & (ULONG)Count));
                Print(Line);
            }

        } else if (Step == L'd' && Number(&At, &Value)) {
            Wait.QuadPart = -(LONGLONG)Value * 10000;
            KeDelayExecutionThread(KernelMode, FALSE, &Wait);

        } else {
            Print("(a step not understood: the script ends here)\r\n");
            break;
        }

        while (*At != 0 && *At != L';') {
            At += 1;
        }
    }

    for (Index = 0; Index < PageCount; Index += 1) {
        MmUnmapIoSpace(Pages[Index].Virtual, PAGE_SIZE);
    }

    PageCount = 0;
    if (Output != NULL) {
        ZwClose(Output);
        Output = NULL;
    }

    ExFreePool(Script.Buffer);
    return STATUS_UNSUCCESSFUL;
}
