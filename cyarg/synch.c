
#include "synch.h"
#include "memory.h"

#ifdef CYARG_PICO_WFE_SEV_SYNC
#include <pico/sync.h>
#endif // CYARG_PICO_WFE_SEV_SYNC

#include <stdatomic.h>
#include <string.h>
#include <assert.h>
#ifdef CYARG_PTHREADS_SYNC
#include <unistd.h>
#endif // CYARG_PTHREADS_SYNC

typedef struct Sem {
    atomic_int i;
} Sem;

typedef struct List {
    atomic_int r;
    atomic_int w;
    int n;
    int z;
    char *buffer;
} List;

typedef struct OneOf {
    SynchList **lists;
    int n;
} OneOf;

typedef struct Mutex {
    atomic_bool l;
} Mutex;

_Static_assert(sizeof (SynchSem) >= sizeof (Sem) , "increase CYARG_SEM_SIZE");
_Static_assert(sizeof (SynchList) >= sizeof (List) , "increase CYARG_LIST_SIZE");
_Static_assert(sizeof (SynchMutex) >= sizeof (Mutex) , "increase CYARG_MUTEX_SIZE");

static void synchWaitEvent(void);
static void synchSendEvent(void);

void synchSemInit(SynchSem *ss, int initialCount) {
    Sem *s = (Sem *)ss;
    atomic_store(&s->i, initialCount);
}

void synchSemWait(SynchSem *ss) {
    Sem *s = (Sem *)ss;
    int p = 0;
    while (p <= 0) {
        p = atomic_fetch_sub(&s->i, 1);
        if (p <= 0) {
            atomic_fetch_add(&s->i, 1);
            synchWaitEvent();
        }
    }
}

bool synchSemTryWait(SynchSem *ss) {
    Sem *s = (Sem *)ss;
    int p = atomic_fetch_sub(&s->i, 1);
    if (p <= 0) {
        atomic_fetch_add(&s->i, 1);
        return false;
    }
    return true;
}

void synchSemSignal(SynchSem *ss) {
    Sem *s = (Sem *)ss;
    atomic_fetch_add(&s->i, 1);
    synchSendEvent();
}

void synchListInit(SynchList *sl, int nItems, int itemSize) {
    List *l = (List *)sl;
    atomic_store(&l->r, 0);
    atomic_store(&l->w, 0);
    l->buffer = vm_reallocate(l->buffer, (size_t)(nItems * itemSize));
    l->n = nItems;
    l->z = itemSize;
}

void synchListDestroy(SynchList *sl) {
    List *l = (List *)sl;
    l->buffer = vm_reallocate(l->buffer, 0);
}

void synchListPushBack(SynchList *sl, void const *item) {
    while (!synchListTryPushBack(sl, item)) {
        synchWaitEvent();
    }
}

bool synchListTryPushBack(SynchList *sl, void const *item) {
    List *l = (List *)sl;
    int write = atomic_load(&l->w);
    int writeTo;
    if (write == l->n) {
        writeTo = 0;
    } else {
        writeTo = write;
    }
    if (write != atomic_load(&l->r)) {
        memcpy(&l->buffer[writeTo * l->z], item, l->z);
        atomic_store(&l->w, writeTo + 1);
        return true;
    }

    return false;
}

void synchListPopFront(SynchList *sl, void *item) {
    while (!synchListTryPopFront(sl, item)) {
        synchWaitEvent();
    }
}

bool synchListTryPopFront(SynchList *sl, void *item) {
    List *l = (List *)sl;
    int read = atomic_load(&l->r);
    if (read == atomic_load(&l->w)) {
        return false;
    }
    int readFrom;
    if (read == l->n) {
        readFrom = 0;
    } else {
        readFrom = read;
    }
    memcpy(item, &l->buffer[readFrom * l->z], l->z);
    atomic_store(&l->r, readFrom + 1);

    return true;
}

void *synchListFront(SynchList const *sl) {
    List *l = (List *)sl;
    int read = atomic_load(&l->r);
    if (read == atomic_load(&l->w)) {
        return 0;
    }
    int readFrom;
    if (read == l->n) {
        readFrom = 0;
    } else {
        readFrom = read;
    }

    return &l->buffer[readFrom * l->z];
}

void *synchListNext(SynchList const *sl, void const *previous) {
    List *l = (List *)sl;
    int read = (int)((l->buffer - (char *)previous) / l->z);
    if (read == atomic_load(&l->w)) {
        return 0;
    }
    int readFrom;
    if (read == l->n) {
        readFrom = 0;
    } else {
        readFrom = read;
    }

    return &l->buffer[readFrom * l->z];
}

void synchOneOfInit(SynchOneOf *soo, int numberOfLists, SynchList **synchLists) {
    OneOf *oo = (OneOf *)soo;
    oo->lists = vm_reallocate(oo->lists, (size_t)(sizeof (List *) * numberOfLists));
    for (int i = 0; i < numberOfLists; i++) { // todo memcpy
        oo->lists[i] = synchLists[i];
    }
    oo->n = numberOfLists;
}

void synchOneOfDestroy(SynchOneOf *soo) {
    OneOf *oo = (OneOf *)soo;
    vm_free(oo->lists);
}

void synchOneOfPop(SynchOneOf *soo, void *item) {
    OneOf *oo = (OneOf *)soo;
    bool found = false;
    while (!found) {
        for (int i = 0; i < oo->n; i++) {
            bool success = synchListTryPopFront(oo->lists[i], item);
            if (success) return;
        }
        synchWaitEvent();
    }
}

void synchMutexInit(SynchMutex *sm) {
    Mutex *m = (Mutex *)sm;
    atomic_store(&m->l, false);
}

void synchMutexLock(SynchMutex *sm) {
    Mutex *m = (Mutex *)sm;
    bool expected = 0;
    bool locked = false;
    while (!locked) {
        locked = atomic_compare_exchange_strong(&m->l, &expected, true);
        if (!locked) synchWaitEvent();
    }
}

bool synchMutexTryLock(SynchMutex *sm) {
    Mutex *m = (Mutex *)sm;
    bool expected = 0;
    bool locked = atomic_compare_exchange_strong(&m->l, &expected, true);
    return locked;
}

void synchMutexUnlock(SynchMutex *sm) {
    Mutex *m = (Mutex *)sm;
    bool expected = 1;
    bool wasLocked = atomic_compare_exchange_strong(&m->l, &expected, false);
    assert(wasLocked);
    synchSendEvent();
}

#ifdef CYARG_PICO_WFE_SEV_SYNC
void synchWaitEvent() {
    __wfe();
}

void synchSendEvent() {
    __sev();
}
#endif // CYARG_PICO_WFE_SEV_SYNC

#ifdef CYARG_PTHREADS_SYNC
void synchWaitEvent() {
    usleep(10000);
}

void synchSendEvent() {
}
#endif // CYARG_PTHREADS_SYNC
