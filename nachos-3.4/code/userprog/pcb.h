// pcb.h
//	Process Control Block, plus the global table that hands out pids.
//	One global instance, pcbTable, is created in system.cc.

#ifndef PCB_H
#define PCB_H

#include "machine.h"
#include "bitmap.h"

class Thread;
class Lock;
class Condition;

#define MAX_PROCESSES 32

class PCB {
  public:
    PCB(PCB *parentProcess, Thread *processThread);
    ~PCB();

    int pid;              // set by PCBTable::Alloc
    PCB *parent;          // NULL for the first process
    Thread *thread;       // kernel thread running this process
    int startRegs[NumTotalRegs];   // child start state for Fork

    // For Exit / Join (Andrei)
    int exitStatus;
    bool exited;
    bool killPending;
    PCB *waitingOn;
    Lock *joinLock;
    Condition *joinCond;

    // Exited children that haven't been joined yet, oldest first. Their pids
    // are already free for reuse, so Join finds them here, not in PCBTable.
    PCB *zombieHead;
    PCB *zombieTail;
    PCB *zombieNext;
    void AddZombie(PCB *zombie);
    PCB *FindZombie(int childPid);	// oldest zombie with this pid, or NULL
    void RemoveZombie(PCB *zombie);
    void FreeZombies();
};

class PCBTable {
  public:
    PCBTable();
    ~PCBTable();

    int  Alloc(PCB *pcb);   // lowest free pid >= 1, or -1 if the table is full
    void Free(int pid);
    PCB *Get(int pid);      // NULL if the pid is out of range or unused
    void ReparentChildren(PCB *parent);

  private:
    BitMap *pids;
    PCB *table[MAX_PROCESSES];
    Lock *lock;
};

#endif // PCB_H
