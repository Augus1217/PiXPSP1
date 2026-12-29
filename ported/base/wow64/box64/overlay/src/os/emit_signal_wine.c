/*
 * PiXP: stands for Box64's src/os/emit_signal_wine.c (Copyright 2022-2025 Andre Zwing, 2023 Alexandre Julliard):
 * the exceptions Box64 raises for the x86 program, with the codes Windows gives them, through glue.c.
 */
#include <windows.h>
#include <winternl.h>
#include <ntstatus.h>
#include <stdint.h>

#include "x64_signals.h"
#include "x64emu.h"
#include "emu/x64emu_private.h"
#include "regs.h"

void PixpRaiseInterrupt(x64emu_t* emu, int num, ULONG address, ULONG eip);
void PixpRaiseStatus(x64emu_t* emu, NTSTATUS status, ULONG address);

/* whether the instruction is one of the kernel (or of the devices), which XP tells from other protection faults */
static int is_privileged(const uint8_t* p)
{
    int i;

    for (i = 0; i < 14; i++, p++) {
        switch (*p) {
            case 0x26: case 0x2e: case 0x36: case 0x3e: case 0x64: case 0x65:
            case 0x66: case 0x67: case 0xf0: case 0xf2: case 0xf3:
                continue;
        }
        break;
    }
    switch (*p) {
        case 0x6c: case 0x6d: case 0x6e: case 0x6f:             /* INS, OUTS */
        case 0xe4: case 0xe5: case 0xe6: case 0xe7:             /* IN, OUT */
        case 0xec: case 0xed: case 0xee: case 0xef:
        case 0xf4: case 0xfa: case 0xfb:                        /* HLT, CLI, STI */
            return 1;
        case 0x0f:
            switch (p[1]) {
                case 0x00: return ((p[2] >> 3) & 7) == 2 || ((p[2] >> 3) & 7) == 3; /* LLDT, LTR */
                case 0x01: i = (p[2] >> 3) & 7; return i == 2 || i == 3 || i == 6 || i == 7; /* LGDT, LIDT, LMSW, INVLPG */
                case 0x06: case 0x08: case 0x09:                /* CLTS, INVD, WBINVD */
                case 0x20: case 0x21: case 0x22: case 0x23:     /* MOV with CR, DR */
                case 0x30: case 0x32: case 0x33:                /* WRMSR, RDMSR, RDPMC */
                    return 1;
            }
    }
    return 0;
}

void EmitSignal(x64emu_t* emu, int sig, void* addr, int code)
{
    ULONG at = (ULONG)(ULONG_PTR)addr;

    switch (sig) {
        case X64_SIGILL:
            PixpRaiseStatus(emu, STATUS_ILLEGAL_INSTRUCTION, at);
            break;
        case X64_SIGTRAP:
            if (code == 1) {
                /* (the processor clears the flag as it traps) */
                emu->eflags.x64 &= ~(1u << F_TF);
                PixpRaiseInterrupt(emu, 1, at, at);
            } else
                PixpRaiseInterrupt(emu, 3, (ULONG)R_RIP - 1, (ULONG)R_RIP);
            break;
        case X64_SIGSEGV:
            if (code == 0xb09d)
                PixpRaiseStatus(emu, STATUS_ARRAY_BOUNDS_EXCEEDED, at);
            else if (is_privileged((const uint8_t*)(ULONG_PTR)at))
                PixpRaiseStatus(emu, STATUS_PRIVILEGED_INSTRUCTION, at);
            else
                PixpRaiseStatus(emu, STATUS_ACCESS_VIOLATION, at);
            break;
        default:
            PixpRaiseStatus(emu, STATUS_ACCESS_VIOLATION, at);
            break;
    }
}

void CheckExec(x64emu_t* emu, uintptr_t addr)
{
}

/* whether the divisor of the DIV or IDIV at p is 0; Box64 has one signal for that and for a quotient too large */
static int divisor_is_zero(x64emu_t* emu, const uint8_t* p)
{
    ULONG a, seg = 0;
    int i, opsize = 4, mod, rm;

    for (i = 0; i < 14; i++, p++) {
        if (*p == 0x66)
            opsize = 2;
        else if (*p == 0x64)
            seg = (ULONG)emu->segs_offs[_FS];
        else if (*p == 0x67)
            return 1;                                           /* (16-bit addresses are not worked out) */
        else if (*p != 0x26 && *p != 0x2e && *p != 0x36 && *p != 0x3e && *p != 0x65 && *p != 0xf0 && *p != 0xf2 && *p != 0xf3)
            break;
    }
    if (*p == 0xf6)
        opsize = 1;
    else if (*p != 0xf7)
        return 1;                                               /* AAM 0 */
    mod = p[1] >> 6;
    rm = p[1] & 7;
    p += 2;
    if (mod == 3) {
        a = (ULONG)emu->regs[opsize == 1 ? rm & 3 : rm].q[0];
        if (opsize == 1)
            return ((rm & 4 ? a >> 8 : a) & 0xff) == 0;
        return (opsize == 2 ? a & 0xffff : a) == 0;
    }
    if (rm == 4) {
        int sib = *p++, base = sib & 7, index = (sib >> 3) & 7;

        a = index == 4 ? 0 : (ULONG)emu->regs[index].q[0] << (sib >> 6);
        if (base == 5 && mod == 0) {
            a += *(const UNALIGNED ULONG*)p;
        } else
            a += (ULONG)emu->regs[base].q[0];
    } else if (rm == 5 && mod == 0)
        a = *(const UNALIGNED ULONG*)p;
    else
        a = (ULONG)emu->regs[rm].q[0];
    if (mod == 1)
        a += (LONG)(signed char)*p;
    else if (mod == 2)
        a += *(const UNALIGNED ULONG*)p;
    a += seg;
    switch (opsize) {
        case 1: return *(const uint8_t*)(ULONG_PTR)a == 0;
        case 2: return *(const UNALIGNED USHORT*)(ULONG_PTR)a == 0;
        default: return *(const UNALIGNED ULONG*)(ULONG_PTR)a == 0;
    }
}

void EmitDiv0(x64emu_t* emu, void* addr, int code)
{
    PixpRaiseStatus(emu, divisor_is_zero(emu, (const uint8_t*)addr) ? STATUS_INTEGER_DIVIDE_BY_ZERO : STATUS_INTEGER_OVERFLOW, (ULONG)(ULONG_PTR)addr);
}

/* INT 3; Box64 is behind the instruction */
void EmuInt3(void* emuptr, void* addr)
{
    x64emu_t* emu = (x64emu_t*)emuptr;

    PixpRaiseInterrupt(emu, 3, (ULONG)R_RIP - 1, (ULONG)R_RIP);
}
