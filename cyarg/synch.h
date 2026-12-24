#ifndef cyarg_synch_h
#define cyarg_synch_h

#include <stdint.h>
#include <stdbool.h>

// basic synchronisation primitives that use one spinlock on RP2040, and exclusive access on RP2350
// on both µcontrollers WFE is used to block and SEV is used to trigger all waiting contexts to check the release condition
// on test-system builds waits spin - there is no power saving
//
// the primitives (except init) may be performed on either core or from within interrupt handlers.
// however, if a waiting primitive (synchSemWait, synchListPushBack, synchListPopFront, synchMutexLock)
// is called from within an interrupt it may only be released from a higher priority interrupt handler.
//
// list allows a single writer and a single reader. to use with multiple readers or writers enclose within a mutex (or two)

#define CYARG_SEM_SIZE 1
#define CYARG_LIST_SIZE 3
#define CYARG_MUTEX_SIZE 1
#define CYARG_ONE_OFSIZE 1

typedef struct Value Value;

typedef struct SynchSem {
    uint64_t i[CYARG_SEM_SIZE];
} SynchSem;

typedef struct SynchList {
    uint64_t i[CYARG_LIST_SIZE];
} SynchList;

typedef struct SynchMutex {
    uint64_t i[CYARG_MUTEX_SIZE];
} SynchMutex;

typedef struct SynchOneOf {
    uint64_t i[CYARG_ONE_OFSIZE];
} SynchOneOf;

void synchSemInit(SynchSem *, int initialCount);
void synchSemWait(SynchSem *, SynchMutex *); // mutex is optional - it is unlocaked while waiting and locked before return
bool synchSemTryWait(SynchSem *); // returns false if the semaphore is zero
void synchSemSignal(SynchSem *);

void synchListInit(SynchList *, int nItems, int itemSize);
void synchListDestroy(SynchList *);
void synchListPushBack(SynchList *, SynchMutex *, void const *item); // mutex is optional - it is unlocaked while waiting and locked before return
bool synchListTryPushBack(SynchList *, void const *item); // returns false if the list is full
void synchListPopFront(SynchList *, SynchMutex *, void *item); // mutex is optional - it is unlocaked while waiting and locked before return
bool synchListTryPopFront(SynchList *, void *item); // returns false if the list is empty
// iterators -- not protected so can race if push or pop during iteration
void *synchListFront(SynchList const *);
void *synchListNext(SynchList const *, void const *previous);

void synchOneOfInit(SynchOneOf *, int numberOfLists, SynchList **);
void synchOneOfDestroy(SynchOneOf *);
void synchOneOfPop(SynchOneOf *, Value *resultArray); // I wanted to keep this generic but using the group’s value array make this simpler

void synchMutexInit(SynchMutex *);
void synchMutexLock(SynchMutex *);
bool synchMutexTryLock(SynchMutex *); // returns false if the mutex is already locked
void synchMutexUnlock(SynchMutex *);

#endif // !cyarg_synch_h
