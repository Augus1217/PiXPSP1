//
// ehtest: does a C++ exception run the destructors of the frames it leaves?
// Writes what happened to standard output and to the file named on the
// command line (default C:\ehtest.txt). Each line ends in "ok" or "WRONG".
//

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <io.h>

extern "C++" bool __cdecl __uncaught_exception();

static int Destroyed;
static FILE *Out;

// How often each thing happened: a bit set twice is still one bit.
static int Finals;              // __finally blocks run
static int Filters;             // __except filters asked
static int Resumed;             // __except blocks entered that had no business to be
static int Live;                // objects thrown that exist
static int Copies;              // objects thrown ever made
static int Unwinding;           // destructors that were told an exception is in flight

static void Say(const char *What, int Good)
{
    printf("  (destroyed %d) ", Destroyed);
    if (Out != NULL) {
        fprintf(Out, "(destroyed %d) ", Destroyed);
    }

    printf("%s: %s\n", What, Good ? "ok" : "WRONG");
    if (Out != NULL) {
        fprintf(Out, "%s: %s\r\n", What, Good ? "ok" : "WRONG");
        fflush(Out);
    }
}

class Guard {
public:
    Guard(int Bit) : _bit(Bit) {}
    ~Guard() { Destroyed |= _bit; }
private:
    int _bit;
};

struct Error {
    int Code;
    Error(int c) : Code(c) {}
};

static void Thrower(int Code)
{
    Guard g(4);
    throw Error(Code);
}

static void Raise(int Code)
{
    throw Error(Code);
}

static void Finally(int Code)
{
    __try {
        Raise(Code);
    } __finally {
        Destroyed |= 8;
    }
}

static void Middle(int Code)
{
    Guard g(2);
    Thrower(Code);
}

// An object thrown that counts itself.
struct Counted {
    int Code;
    Counted(int c) : Code(c) { Live++; Copies++; }
    Counted(const Counted &o) : Code(o.Code) { Live++; Copies++; }
    ~Counted() { Live--; }
};

struct Other {
    int Code;
    Other(int c) : Code(c) {}
};

// A destructor that asks why it runs.
class Asker {
public:
    ~Asker() { if (__uncaught_exception()) Unwinding++; }
};

static void CountedFinally(int Code)
{
    __try {
        Raise(Code);
    } __finally {
        Finals++;
    }
}

static void ThrowCounted(int Code)
{
    Asker a;
    throw Counted(Code);
}

static void CountedThroughFinally(int Code)
{
    __try {
        ThrowCounted(Code);
    } __finally {
        Finals++;
    }
}

// catch, then throw something else to the caller, a __finally below the catch
static void CatchThrowOther(int Code)
{
    try {
        CountedFinally(Code);
    } catch (Error &e) {
        throw Other(e.Code + 100);
    }
}

// catch (...) and throw again, to the caller
static void CatchRethrow(int Code)
{
    Guard g(16);
    try {
        CountedThroughFinally(Code);
    } catch (...) {
        throw;
    }
}

static int Filter(unsigned long Code)
{
    Filters++;
    return Code == 0xE0000001 ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

static void Filtered(int Code)
{
    __try {
        Raise(Code);
    } __except (Filter(GetExceptionCode())) {
        Resumed++;
    }
}

// a catch block that raises an exception of C: the filter below it, whose function is gone, is not to be asked
static void CatchRaise(int Code)
{
    try {
        Filtered(Code);
    } catch (Error &) {
        RaiseException(0xE0000001, 0, 0, NULL);
    }
}

static int RaisedOut(int Code)
{
    __try {
        CatchRaise(Code);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
    return 0;
}

static void Fault()
{
    volatile int *p = NULL;

    *p = 1;
}

// an access violation caught by catch (...) and thrown again
static void CatchFaultRethrow()
{
    Guard g(64);
    try {
        Fault();
    } catch (...) {
        throw;
    }
}

static unsigned long SeenCode;

static int FaultRethrown()
{
    __try {
        CatchFaultRethrow();
    } __except (SeenCode = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return 1;
    }
    return 0;
}

static int FaultRethrownToCatch()
{
    int Seen = 0;

    try {
        CatchFaultRethrow();
    } catch (Counted &) {
        Seen = -1;
    } catch (...) {
        Seen = 1;
    }
    return Seen;
}

// the handler function of a catch (...): throws the exception again and catches it by its type
static int WhatIsIt()
{
    try {
        throw;
    } catch (Counted &c) {
        return c.Code;
    } catch (...) {
        return -1;
    }
}

// a catch inside a catch, left for the function at once
static int NestedReturn()
{
    try {
        ThrowCounted(1);
    } catch (Counted &) {
        Guard g(32);
        try {
            ThrowCounted(2);
        } catch (Counted &c) {
            return c.Code;
        }
    }
    return 0;
}

// a catch inside a catch, each ended in turn
static int NestedThrough()
{
    int Seen = 0;

    try {
        ThrowCounted(1);
    } catch (Counted &a) {
        try {
            ThrowCounted(2);
        } catch (Counted &b) {
            Seen = b.Code * 10;
        }
        Seen += a.Code;
    }
    return Seen;
}

// the same exception caught again inside the catch block, which then ends
static int RethrowInside()
{
    int Seen = 0;

    try {
        ThrowCounted(6);
    } catch (Counted &) {
        try {
            throw;
        } catch (Counted &c) {
            Seen = c.Code;
        }
        Seen += Live * 100;             // (the object is still there for the outer catch)
    }
    return Seen;
}

int __cdecl main(int argc, char **argv)
{
    int Caught;

    Out = fopen(argc > 1 ? argv[1] : "C:\\ehtest.txt", "w");

    // a throw and its catch in one function, an object between them
    Destroyed = 0; Caught = 0;
    try {
        Guard g(1);
        throw Error(7);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch in the same function", Caught == 7);
    Say("destructor of the object of the try block", Destroyed == 1);

    // a throw two calls down, an object in each frame
    Destroyed = 0; Caught = 0;
    try {
        Guard g(1);
        Middle(9);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch two calls up", Caught == 9);
    Say("destructors of the three frames", Destroyed == 7);

    // catch (...) and a throw again from the handler
    Destroyed = 0; Caught = 0;
    try {
        try {
            Guard g(1);
            Thrower(3);
        } catch (...) {
            Caught = 1;
            throw;
        }
    } catch (Error &e) {
        Caught += e.Code;
    }
    Say("catch (...), then the same exception again", Caught == 4);
    Say("destructors with a rethrow", Destroyed == 5);

    // a termination handler of C, run by the unwind of a C++ exception caught above it
    Destroyed = 0; Caught = 0;
    try {
        Finally(5);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch above a function with __finally", Caught == 5);
    Say("the __finally block", Destroyed == 8);

    // the same, the catch above throwing the exception again: the __finally block runs once
    Finals = 0; Caught = 0; Live = 0; Destroyed = 0; Unwinding = 0;
    try {
        CatchRethrow(5);
    } catch (Counted &c) {
        Caught = c.Code;
    }
    Say("rethrow above a function with __finally", Caught == 5);
    printf("  (finals %d) ", Finals);
    Say("the __finally block below a rethrow runs once", Finals == 1);
    Say("the object of the function that rethrew", Destroyed == 16);
    Say("the object thrown is destroyed after a rethrow", Live == 0);
    Say("a destructor is told of the exception in flight", Unwinding == 1);

    // the catch above throwing something else
    Finals = 0; Caught = 0;
    try {
        CatchThrowOther(5);
    } catch (Other &o) {
        Caught = o.Code;
    }
    Say("a throw out of a catch block", Caught == 105);
    printf("  (finals %d) ", Finals);
    Say("the __finally block below it runs once", Finals == 1);

    // an exception of C out of a catch block
    Filters = 0; Resumed = 0;
    Caught = RaisedOut(5);
    Say("an exception of C out of a catch block", Caught == 1);
    printf("  (filters %d, resumed %d) ", Filters, Resumed);
    Say("the filter of a function already left is not asked", Filters == 1 && Resumed == 0);

    // the function that tells what a catch (...) caught
    Live = 0; Caught = 0;
    try {
        ThrowCounted(8);
    } catch (...) {
        Caught = WhatIsIt();
    }
    Say("rethrow in a function called from the catch", Caught == 8);
    Say("its object is destroyed once", Live == 0);

    // catch blocks in catch blocks
    Live = 0; Destroyed = 0;
    Caught = NestedThrough();
    Say("a catch in a catch", Caught == 21);
    Say("both objects thrown are destroyed", Live == 0);

    Live = 0; Destroyed = 0;
    Caught = NestedReturn();
    Say("a return out of a catch in a catch", Caught == 2);
    Say("the object of the outer catch block", Destroyed == 32);
    printf("  (live %d) ", Live);
    Say("both objects thrown are destroyed", Live == 0);

    // the exception thrown again and caught in the catch block itself
    Live = 0;
    Caught = RethrowInside();
    Say("rethrow caught inside the catch block", Caught == 106);
    Say("its object is destroyed once", Live == 0);

    // an exception of the machine through catch (...) { throw; }
    SeenCode = 0; Destroyed = 0;
    Caught = FaultRethrown();
    printf("  (code %08lx) ", SeenCode);
    Say("an access violation thrown again is still one", Caught == 1 && SeenCode == 0xC0000005);
    Say("the object of the function that threw it again", Destroyed == 64);
    Caught = FaultRethrownToCatch();
    Say("and is caught by an outer catch (...)", Caught == 1);

    // many times over: nothing is left behind from one to the next
    Live = 0; Finals = 0; Caught = 0;
    for (int i = 0; i < 2000; i++) {
        try {
            CatchRethrow(i);
        } catch (Counted &c) {
            Caught += (c.Code == i);
        }
        Caught += (NestedReturn() == 2);
    }
    Say("two thousand rethrows and nested returns", Caught == 4000 && Live == 0 && Finals == 2000);

    // and the first test still works after all that
    Destroyed = 0; Caught = 0;
    try {
        Guard g(1);
        Middle(9);
    } catch (Error &e) {
        Caught = e.Code;
    }
    Say("catch two calls up, at the end", Caught == 9 && Destroyed == 7);

    if (Out != NULL) {
        // (to the disk now: run as the initial command of the session manager, the system stops when this ends)
        fflush(Out);
        _commit(_fileno(Out));
        fclose(Out);
    }
    return 0;
}
