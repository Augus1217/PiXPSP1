/*++

Module Name:

    main.c

Abstract:

    This module is the entry of the ARC firmware of the Raspberry Pi 2 from
    the reset stub (the FW\MIPS\FWENTRY.C and the selftest): it sets up the
    exception vectors, turns on the MMU, initializes the system parameter
    block, the serial port and the video, from when on it takes the
    asynchronous aborts (the bus errors of writes), and runs the boot manager.

--*/

#include "fwp.h"
#include "fwstring.h"

VOID
FwSystemBlockInitialize (
    VOID
    );

VOID
FwExceptionReport (
    IN ULONG Vector,
    IN ULONG ReturnAddress,
    IN ULONG Psr
    )

/*++

Routine Description:

    This routine displays an exception the firmware does not handle, taken
    through its vectors (FwExceptionVectors), and stops the processor.

Arguments:

    Vector - The number of the vector.

    ReturnAddress - The link register of the exception.

    Psr - The program status of the code that took it.

--*/

{
    static PCHAR Names[] = {"reset", "undefined instruction", "supervisor call", "prefetch abort",
                            "data abort", "reserved", "interrupt", "fast interrupt"};
    static BOOLEAN Reported;

    if (!Reported) {
        Reported = TRUE;
        FwPrint("\r\nFirmware exception: %s, lr %08lx, psr %08lx, dfsr %08lx at %08lx, ifsr %08lx at %08lx\r\n",
                Names[Vector], ReturnAddress, Psr,
                _MoveFromCoprocessor(15, 0, 5, 0, 0), _MoveFromCoprocessor(15, 0, 6, 0, 0),
                _MoveFromCoprocessor(15, 0, 5, 0, 1), _MoveFromCoprocessor(15, 0, 6, 0, 2));
    }

    for (;;) {
        __wfi();
    }
}

VOID
FwEnableAsynchronousAborts (
    VOID
    );

volatile ULONG FwProcessorsReleased;

VOID
FwStartProcessors (
    VOID
    )

/*++

Routine Description:

    This routine releases the secondary processors into the firmware, once the
    translation table and the restart blocks are built: those QEMU started at
    the entry wait for the release, those the Raspberry Pi firmware holds
    enter at the address their mailbox 3 receives.

--*/

{
    ULONG Number;

    FwProcessorsReleased = TRUE;
    __dsb(_ARM_BARRIER_SY);
    for (Number = 1; Number < ARC_PROCESSORS; Number += 1) {
        LOCAL_MAILBOX3_SET(Number) = (ULONG)FwStart & ~3;
    }

    __dsb(_ARM_BARRIER_SY);
    __sev();
}

VOID
FwSecondaryStartup (
    IN ULONG Number
    )

/*++

Routine Description:

    This routine is entered from the reset stub on a secondary processor, on
    its own stack with the MMU off: it takes the firmware's vectors, waits for
    the boot processor to release it, turns on the MMU and waits for its start
    in the firmware (FwProcessorSystemBoot).

Arguments:

    Number - Supplies the number of the processor.

--*/

{
    _MoveToCoprocessor((ULONG)FwExceptionVectors & ~1, 15, 0, 12, 0, 0);
    __isb(_ARM_BARRIER_SY);
    while (FwProcessorsReleased == FALSE) {
        __wfe();
    }

    LOCAL_MAILBOX3_CLEAR(Number) = 0xFFFFFFFF;

    FwMmuInitializeProcessor();
    FwProcessorSystemBoot(Number);
}

//
// The light of a BCM2711 board (GPIO 42: the green light of a Raspberry Pi 4,
// the light beside the keyboard of a Pi 400, which the GPU firmware leaves
// on), for a board that stays at the coloured square of the GPU firmware:
// the firmware has no other way to say where it is before its display works
// (the owner's Pi 400, 2026-12-26; the ARM64 firmware has had the same since
// its first board).
//
//   stays on, never off    the GPU firmware did not start this firmware
//   goes off and stays off it started, and stopped before or in its
//                          translation tables
//   one short flash        the translation is on; it stopped in the system
//                          block or releasing the other processors
//   two short flashes      the processors are released; it stopped asking
//                          the GPU for its display
//   five long flashes      the display was not given (the firmware goes on,
//                          on the serial port)
//   off for a second, then the display works: what follows is on the screen
//   on and steady          (of the display the GPU gave: its first, HDMI 0)
//
// The pauses are by the counter of the processor, which needs nothing of
// the firmware.
//

#define FW_LIGHT_SELECT (*(volatile ULONG *)0xFE200010)
#define FW_LIGHT_SET    (*(volatile ULONG *)0xFE200020)
#define FW_LIGHT_CLEAR  (*(volatile ULONG *)0xFE20002C)
#define FW_LIGHT_BIT    (1 << (42 - 32))

static
VOID
FwLight (
    IN BOOLEAN On
    )
{
    if (FwBcm2711) {
        if (On) {
            FW_LIGHT_SET = FW_LIGHT_BIT;
        } else {
            FW_LIGHT_CLEAR = FW_LIGHT_BIT;
        }
    }
}

static
VOID
FwLightDelay (
    IN ULONG Milliseconds
    )
{
    ULONG Frequency = _MoveFromCoprocessor(15, 0, 14, 0, 0);
    ULONGLONG Start = _MoveFromCoprocessor64(15, 1, 14);

    if (Frequency == 0) {
        Frequency = 54000000;
    }

    while ((_MoveFromCoprocessor64(15, 1, 14) - Start) < (ULONGLONG)(Frequency / 1000) * Milliseconds) {
    }
}

static
VOID
FwLightFlash (
    IN ULONG Count,
    IN ULONG Milliseconds
    )
{
    if (!FwBcm2711) {
        return;
    }

    FwLightDelay(400);
    while (Count != 0) {
        FwLight(TRUE);
        FwLightDelay(Milliseconds);
        FwLight(FALSE);
        FwLightDelay(Milliseconds);
        Count -= 1;
    }

    FwLightDelay(400);
}

VOID
cmain (
    VOID
    )
{
    _MoveToCoprocessor((ULONG)FwExceptionVectors & ~1, 15, 0, 12, 0, 0);
    __isb(_ARM_BARRIER_SY);
    FwSocInitialize();
    if (FwBcm2711) {

        //
        // (the pin an output, and the light off: this firmware runs)
        //

        FW_LIGHT_SELECT = (FW_LIGHT_SELECT & ~(7 << 6)) | (1 << 6);
        FwLight(FALSE);
    }

    FwMmuInitialize();
    FwLightFlash(1, 150);
    FwSystemBlockInitialize();
    FwStartProcessors();
    FwLightFlash(2, 150);
    SerialBootSetup(SERIAL_PORT0_BASE);
    SerialOutput = TRUE;
    DisplayOutput = DisplayBootInitialize() == ESUCCESS;
    if (DisplayOutput) {

        //
        // (a second of darkness first: a light that only ever stayed on would look the same as this)
        //

        FwLightDelay(1000);
        FwLight(TRUE);
    } else {
        FwLightFlash(5, 600);
    }

    FwPrint("\r\n%s\r\n", FW_TITLE_MSG);
    FwEnableAsynchronousAborts();
    FwBootSystem();
}
