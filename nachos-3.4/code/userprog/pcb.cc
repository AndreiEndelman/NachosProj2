// pcb.cc
//	Process Control Block and the global process table.

#include "pcb.h"
#include "synch.h"

PCB::PCB(PCB *parentProcess, Thread *processThread)
{
    pid = -1;
    parent = parentProcess;
    thread = processThread;
    exitStatus = 0;
    exited = false;
    killPending = false;
    waitingOn = NULL;
    zombieHead = zombieTail = zombieNext = NULL;
    joinLock = new Lock("join lock");
    joinCond = new Condition("join condition");
}

PCB::~PCB()
{
    FreeZombies();
    delete joinLock;
    delete joinCond;
}

void
PCB::AddZombie(PCB *zombie)
{
    zombie->zombieNext = NULL;
    if (zombieTail == NULL)
        zombieHead = zombie;
    else
        zombieTail->zombieNext = zombie;
    zombieTail = zombie;
}

PCB *
PCB::FindZombie(int childPid)
{
    for (PCB *z = zombieHead; z != NULL; z = z->zombieNext)
        if (z->pid == childPid)
            return z;
    return NULL;
}

void
PCB::RemoveZombie(PCB *zombie)
{
    PCB *previous = NULL;
    PCB *z = zombieHead;
    while (z != NULL && z != zombie) {
        previous = z;
        z = z->zombieNext;
    }
    if (z == NULL)
        return;
    if (previous == NULL)
        zombieHead = z->zombieNext;
    else
        previous->zombieNext = z->zombieNext;
    if (zombieTail == z)
        zombieTail = previous;
    z->zombieNext = NULL;
}

void
PCB::FreeZombies()
{
    while (zombieHead != NULL) {
        PCB *z = zombieHead;
        zombieHead = z->zombieNext;
        delete z;
    }
    zombieTail = NULL;
}

PCBTable::PCBTable()
{
    pids = new BitMap(MAX_PROCESSES);
    pids->Mark(0);   // never hand out pid 0, so the first process is pid 1 (matches the TA's .out files)
    for (int i = 0; i < MAX_PROCESSES; i++)
        table[i] = NULL;
    lock = new Lock("pcb table lock");
}

PCBTable::~PCBTable()
{
    delete pids;
    delete lock;
}

int
PCBTable::Alloc(PCB *pcb)
{
    lock->Acquire();
    int pid = pids->Find();   // lowest free pid, marked as used
    if (pid != -1) {
        table[pid] = pcb;
        pcb->pid = pid;
    }
    lock->Release();
    return pid;
}

void
PCBTable::Free(int pid)
{
    if (pid <= 0 || pid >= MAX_PROCESSES)
        return;
    lock->Acquire();
    if (pids->Test(pid)) {
        pids->Clear(pid);
        table[pid] = NULL;
    }
    lock->Release();
}

PCB *
PCBTable::Get(int pid)
{
    if (pid <= 0 || pid >= MAX_PROCESSES)
        return NULL;
    lock->Acquire();
    PCB *pcb = table[pid];
    lock->Release();
    return pcb;
}

void
PCBTable::ReparentChildren(PCB *parent)
{
    lock->Acquire();
    for (int pid = 1; pid < MAX_PROCESSES; pid++) {
        PCB *child = table[pid];
        if (child != NULL && child->parent == parent)
            child->parent = NULL;	// exited children are on parent's zombie list
    }
    lock->Release();
}
