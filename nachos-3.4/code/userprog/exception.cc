// exception.cc 
//	Entry point into the Nachos kernel from user programs.
//	There are two kinds of things that can cause control to
//	transfer back to here from user code:
//
//	syscall -- The user code explicitly requests to call a procedure
//	in the Nachos kernel.  Right now, the only function we support is
//	"Halt".
//
//	exceptions -- The user code does something that the CPU can't handle.
//	For instance, accessing memory that doesn't exist, arithmetic errors,
//	etc.  
//
//	Interrupts (which can also cause control to transfer from user
//	code into the Nachos kernel) are handled elsewhere.
//
// For now, this only handles the Halt() system call.
// Everything else core dumps.
//
// Copyright (c) 1992-1993 The Regents of the University of California.
// All rights reserved.  See copyright.h for copyright notice and limitation 
// of liability and disclaimer of warranty provisions.

#include "copyright.h"
#include "system.h"
#include "syscall.h"

//----------------------------------------------------------------------
// ExceptionHandler
// 	Entry point into the Nachos kernel.  Called when a user program
//	is executing, and either does a syscall, or generates an addressing
//	or arithmetic exception.
//
// 	For system calls, the following is the calling convention:
//
// 	system call code -- r2
//		arg1 -- r4
//		arg2 -- r5
//		arg3 -- r6
//		arg4 -- r7
//
//	The result of the system call, if any, must be put back into r2. 
//
// And don't forget to increment the pc before returning. (Or else you'll
// loop making the same system call forever!
//
//	"which" is the kind of exception.  The list of possible exceptions 
//	are in machine.h.
//----------------------------------------------------------------------

#ifdef CHANGED
#include "pcb.h"
#include "memorymanager.h"
#include "synch.h"

//----------------------------------------------------------------------
// AdvancePC
//	Move the user program past the syscall instruction. Without this
//	the program re-runs the same syscall forever.
//----------------------------------------------------------------------

static void
AdvancePC()
{
    machine->WriteRegister(PrevPCReg, machine->ReadRegister(PCReg));
    machine->WriteRegister(PCReg, machine->ReadRegister(NextPCReg));
    machine->WriteRegister(NextPCReg, machine->ReadRegister(NextPCReg) + 4);
}

//----------------------------------------------------------------------
// ForkStart
//	The first thing a forked child's kernel thread runs. A brand-new
//	thread never goes through the restore code in Scheduler::Run(), so
//	load the child's registers and page table here, then start running
//	user code.
//----------------------------------------------------------------------

static void
ForkStart(int unused)
{
    for (int i = 0; i < NumTotalRegs; i++) machine->WriteRegister(i, currentThread->pcb->startRegs[i]);
    currentThread->space->RestoreState();
    CheckForKilledProcess();
    machine->Run();		// never returns
    ASSERT(FALSE);
}

//----------------------------------------------------------------------
// doFork
//	Fork(func): make a child process with a copy of the parent's
//	memory that starts running at "func". Returns the child's pid to
//	the parent, or -1 if there's no room for it.
//----------------------------------------------------------------------

static int
doFork(int funcAddr)
{
    PCB *parentPcb = currentThread->pcb;
    AddrSpace *parentSpace = currentThread->space;

    // pid first: the "not enough memory" message prints the would-be pid
    PCB *childPcb = new PCB(parentPcb, NULL);
    int childPid = pcbTable->Alloc(childPcb);
    if (childPid == -1) {
	delete childPcb;
	return -1;
    }

    // Check there's room before taking any pages
    if ((unsigned int)memManager->NumFreePages() < parentSpace->getNumPages()) {
	printf("Not Enough Memory for Child Process %d\n", childPid);
	pcbTable->Free(childPid);
	delete childPcb;
	return -1;
    }

    Thread *child = new Thread("forked child");
    child->space = new AddrSpace(parentSpace);	// copy of parent's memory
    child->pcb = childPcb;
    childPcb->thread = child;

    // Child starts with the parent's registers (stack pointer, return
    // address, ...), but at funcAddr. When func returns, the child lands
    // right after the Fork() call in the parent's code.
    for (int i = 0; i < NumTotalRegs; i++) childPcb->startRegs[i] = machine->ReadRegister(i);
    childPcb->startRegs[PCReg] = funcAddr;
    childPcb->startRegs[NextPCReg] = funcAddr + 4;
    childPcb->startRegs[PrevPCReg] = funcAddr - 4;

    printf("Process [%d] Fork: start at address [0x%x] with [%d] pages memory\n",
	   parentPcb->pid, funcAddr, child->space->getNumPages());

    child->Fork(ForkStart, 0);	// put the child on the ready list
    return childPid;
}

#define MaxFileNameLen 128

// FALSE on a bad address or no '\0' in the first maxLen bytes

static bool
ReadUserString(int virtAddr, char *buf, int maxLen)
{
    for (int i = 0; i < maxLen; i++) {
	int physAddr;
	if (!currentThread->space->Translate(virtAddr + i, &physAddr))
	    return FALSE;
	buf[i] = machine->mainMemory[physAddr];
	if (buf[i] == '\0')
	    return TRUE;
    }
    return FALSE;
}

// same thread and pid, new program. FALSE means the old one is untouched

static bool
doExec(int nameAddr)
{
    int pid = currentThread->pcb->pid;
    char name[MaxFileNameLen];

    if (!ReadUserString(nameAddr, name, MaxFileNameLen)) {
	DEBUG('a', "Exec: bad filename pointer 0x%x\n", nameAddr);
	return FALSE;
    }
    printf("Exec Program: [%d] loading [%s]\n", pid, name);

    OpenFile *executable = fileSystem->Open(name);
    if (executable == NULL) {
	DEBUG('a', "Exec: can't open %s\n", name);
	return FALSE;
    }

    // no context switch from the page count until the new space is
    // built, or another process could grab the pages we counted on
    IntStatus oldLevel = interrupt->SetLevel(IntOff);

    AddrSpace *oldSpace = currentThread->space;
    int needed = AddrSpace::PagesNeeded(executable);
    if (needed < 0) {
	DEBUG('a', "Exec: %s is not a NOFF file\n", name);
	interrupt->SetLevel(oldLevel);
	delete executable;
	return FALSE;
    }
    // our own pages come back when the old space goes, so count them
    int available = memManager->NumFreePages() + (int)oldSpace->getNumPages();
    if (needed > available) {
	DEBUG('a', "Exec: %s needs %d pages, only %d available\n",
	      name, needed, available);
	interrupt->SetLevel(oldLevel);
	delete executable;
	return FALSE;
    }

    // free the old pages first or the new program might not fit
    delete oldSpace;
    AddrSpace *space = new AddrSpace(executable);
    ASSERT(space->IsValid());		// we already checked it fits
    currentThread->space = space;
    delete executable;

    space->InitRegisters();
    space->RestoreState();
    interrupt->SetLevel(oldLevel);
    DEBUG('a', "Exec: pid %d now running %s, %d pages\n",
	  pid, name, space->getNumPages());
    return TRUE;
}

// Marks the process exited and frees its pid for reuse. If it still has a
// parent, it stays on the parent's zombie list until joined. Returns TRUE if
// nobody can join it, so the caller must delete the PCB. Interrupts must be off.
static bool
PublishExit(PCB *process, int status)
{
    pcbTable->Free(process->pid);
    pcbTable->ReparentChildren(process);
    process->FreeZombies();		// nobody is left to join these

    process->joinLock->Acquire();
    process->exitStatus = status;
    process->exited = TRUE;
    process->waitingOn = NULL;
    if (process->parent != NULL)
	process->parent->AddZombie(process);
    process->joinCond->Broadcast(process->joinLock);
    process->joinLock->Release();
    return process->parent == NULL;
}

static void
TerminateCurrentProcess(int status)
{
    interrupt->SetLevel(IntOff);	// Finish() leaves them off anyway
    Thread *thread = currentThread;
    PCB *process = thread->pcb;

    if (thread->space != NULL) {
	delete thread->space;
	thread->space = NULL;
    }
    process->thread = NULL;
    printf("Process [%d] exits with [%d]\n", process->pid, status);

    if (PublishExit(process, status)) {
	thread->pcb = NULL;
	delete process;
    }
    thread->Finish();
}

// Interrupts are already off (called from doKill).
static void
TerminateReadyProcess(PCB *process)
{
    Thread *thread = process->thread;

    if (thread->space != NULL) {
	delete thread->space;
	thread->space = NULL;
    }
    thread->pcb = NULL;
    process->thread = NULL;
    printf("Process [%d] exits with [-1]\n", process->pid);

    if (PublishExit(process, -1))
	delete process;
    delete thread;
}

static int
doJoin(int pid)
{
    PCB *parent = currentThread->pcb;
    IntStatus oldLevel = interrupt->SetLevel(IntOff);

    // An already-exited child is on our zombie list; its pid may even have
    // been reused by now, so check there before the live table.
    PCB *child = parent->FindZombie(pid);
    if (child == NULL) {
	child = pcbTable->Get(pid);
	if (child == NULL || child == parent || child->parent != parent) {
	    interrupt->SetLevel(oldLevel);
	    return -1;
	}
	child->joinLock->Acquire();
	while (!child->exited) {
	    parent->waitingOn = child;
	    child->joinCond->Wait(child->joinLock);
	    parent->waitingOn = NULL;
	}
	child->joinLock->Release();
    }

    int status = child->exitStatus;
    parent->RemoveZombie(child);
    delete child;
    interrupt->SetLevel(oldLevel);
    return status;
}

static int
doKill(int pid)
{
    IntStatus oldLevel = interrupt->SetLevel(IntOff);
    PCB *caller = currentThread->pcb;
    PCB *target = pcbTable->Get(pid);
    if (target == NULL || target->exited || target->thread == NULL) {
	printf("Process [%d] cannot kill process [%d]: doesn't exist\n",
	       caller->pid, pid);
	interrupt->SetLevel(oldLevel);
	return -1;
    }

    if (target == caller) {
	printf("Process [%d] killed process [%d]\n", caller->pid, pid);
	TerminateCurrentProcess(-1);
	return 0;
    }

    Thread *thread = target->thread;
    ThreadStatus status = thread->getStatus();
    if (status == READY && scheduler->RemoveFromReadyList(thread)) {
	printf("Process [%d] killed process [%d]\n", caller->pid, pid);
	TerminateReadyProcess(target);
	interrupt->SetLevel(oldLevel);
	return 0;
    }

    if (status == BLOCKED) {
	PCB *waitingOn = target->waitingOn;
	target->killPending = TRUE;
	if (waitingOn != NULL) {
	    waitingOn->joinLock->Acquire();
	    waitingOn->joinCond->Broadcast(waitingOn->joinLock);
	    waitingOn->joinLock->Release();
	}
	printf("Process [%d] killed process [%d]\n", caller->pid, pid);
	interrupt->SetLevel(oldLevel);
	return 0;
    }

    printf("Process [%d] cannot kill process [%d]: doesn't exist\n",
	   caller->pid, pid);
    interrupt->SetLevel(oldLevel);
    return -1;
}
#endif // CHANGED

#ifdef CHANGED
void
CheckForKilledProcess()
{
    if (currentThread->pcb != NULL && currentThread->pcb->killPending)
	TerminateCurrentProcess(-1);
}
#endif

void
ExceptionHandler(ExceptionType which)
{
    int type = machine->ReadRegister(2);

#ifdef CHANGED
    if (which == SyscallException) {
	switch (type) {
	case SC_Halt:
	    DEBUG('a', "Shutdown, initiated by user program.\n");
	    interrupt->Halt();
	    break;

	case SC_Fork:
	    printf("System Call: [%d] invoked Fork.\n", currentThread->pcb->pid);
	    machine->WriteRegister(2, doFork(machine->ReadRegister(4)));
	    AdvancePC();
	    break;

	case SC_Exec:
	    printf("System Call: [%d] invoked Exec.\n", currentThread->pcb->pid);
	    if (!doExec(machine->ReadRegister(4))) {
		DEBUG('a', "Exec failed, returning -1\n");
		machine->WriteRegister(2, -1);
		AdvancePC();
	    }
	    // on success don't touch the PC, the new program starts at 0
	    break;

	case SC_Yield:
	    printf("System Call: [%d] invoked Yield.\n", currentThread->pcb->pid);
	    currentThread->Yield();
	    AdvancePC();
	    break;

	case SC_Exit:
	    printf("System Call: [%d] invoked Exit.\n", currentThread->pcb->pid);
	    TerminateCurrentProcess(machine->ReadRegister(4));
	    break;

	case SC_Join:
	    printf("System Call: [%d] invoked Join.\n", currentThread->pcb->pid);
	    machine->WriteRegister(2, doJoin(machine->ReadRegister(4)));
	    AdvancePC();
	    break;

	case SC_Kill:
	    printf("System Call: [%d] invoked Kill.\n", currentThread->pcb->pid);
	    machine->WriteRegister(2, doKill(machine->ReadRegister(4)));
	    AdvancePC();
	    break;

	default:
	    printf("Unexpected system call %d\n", type);
	    ASSERT(FALSE);
	}
    } else {
	printf("Unexpected user mode exception %d %d\n", which, type);
	ASSERT(FALSE);
    }
#else
    if ((which == SyscallException) && (type == SC_Halt)) {
	DEBUG('a', "Shutdown, initiated by user program.\n");
   	interrupt->Halt();
    } else {
	printf("Unexpected user mode exception %d %d\n", which, type);
	ASSERT(FALSE);
    }
#endif
}
