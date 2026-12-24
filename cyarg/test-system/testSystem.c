//
//  testSystem.c
//  yarg
//
//  Created by dlm on 31/10/2025.
//

#if defined(CYARG_FEATURE_TEST_SYSTEM)
#define _GNU_SOURCE
#endif

#include "testSystem.h"

#include "testIntrinsics.h"
#include "../object.h"
#include "../memory.h"
#include "../object_gc.h"
#include "../packed_containers.h"
#include "../yargobject.h"

#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <stdlib.h>
#include <errno.h>
#include <fcntl.h>

enum TsExpectedType
{
    TsExpectedRead,
    TsExpectedReadAny,
    TsExpectedWrite,
    TsExpectedWriteAny
};

typedef struct TsExpected {
    int n_;
    int e_;
    struct TsExpectedItem {
        enum TsExpectedType operation_;
        size_t address_;
        size_t value_;
    } *i_;
    pthread_mutex_t mutex_;
} TsExpected;

typedef struct TsMemory {
    int n_;
    int e_;
    struct TsMemoryItem {
        size_t address_;
        size_t value_;
    } *i_;
    pthread_mutex_t mutex_;
} TsMemory;

typedef struct TsLog {
    int n_;
    int e_;
    char **i_;
} TsLog;

typedef struct TsHandler {
    uint8_t queuePriority_; // highest first
    void (*isr_)(void); // handlers may share an isr_ but not if they share the interruptNumber_ // todo assert on installation
    uint8_t interruptNumber_; // handlers may share an interruptNumber_ but not with a handler in another TsInterruptThread // todo assert on installation
    int ready_;
    int immediate_;
    struct TsHandler *next_;
} TsHandler;

typedef struct TsInterruptThread {
    pthread_mutex_t mutex_; // protects everything in TsInterruptThread including interrupts_ and interrupts_.handlers_
    pthread_t t_;
    sem_t *s_;
    enum TsitState {
        TsitInstalling,
        TsitIdle,
        TsitReady,
        TsitRunningSync,
        TsitRunning1,
        TsitKilled,
        TsitDead
    } state_;
    TsHandler *handlers_; // linked list in priority order
} TsInterruptThread;

typedef struct TsInterruptThreads {
//    pthread_mutex_t smutex_; // protects numWaiting_ and threads_
    TsInterruptThread t_[4]; // one for each priority 0 is lowest, 3 is highest
} TsInterruptThreads;

typedef struct TestSystem
{
    int mainAndSecondaryPri_;

    sem_t *mainSync_;
    sem_t *secondarySync_; // todo TBI

    pthread_t mainThread;
    pthread_t secondaryThread; // todo TBI

    TsExpected expected_;
    TsMemory memory_;
    TsInterruptThreads interruptThreads_;

    pthread_mutex_t logMutex_;
    TsLog log_;
} TestSystem;

static void *simulateInterruptPriority(void *); // thread entry

static TestSystem *self(void);
static void extend(void *, size_t); // ensure appropriate mutex is held

static size_t sRead(size_t address);
static void sWrite(size_t address, size_t value);
static void addInterruptHandler(uint32_t intId, void (*address)(void), uint32_t priority);
static void removeInterruptHandler(uint32_t intId, void (*address)(void));
static void tslog(char const *, ...);

struct { char *name; int number_; } lut[] =
{
    {"TIMER_IRQ_0", 0},
    {"TIMER_IRQ_1", 1},
    {"TIMER_IRQ_2", 2},
    {"TIMER_IRQ_3", 3},
    {"PWM_IRQ_WRAP", 4},
    {"USBCTRL_IRQ", 5},
    {"XIP_IRQ", 6},
    {"PIO0_IRQ_0", 7},
    {"PIO0_IRQ_1", 8},
    {"PIO1_IRQ_0", 9},
    {"PIO1_IRQ_1", 10},
    {"DMA_IRQ_0", 11},
    {"DMA_IRQ_1", 12},
    {"IO_IRQ_BANK0", 13},
    {"IO_IRQ_QSPI", 14},
    {"SIO_IRQ_PROC0", 15},
    {"SIO_IRQ_PROC1", 16},
    {"CLOCKS_IRQ", 17},
    {"SPI0_IRQ", 18},
    {"SPI1_IRQ", 19},
    {"UART0_IRQ", 20},
    {"UART1_IRQ", 21},
    {"ADC0_IRQ_FIFO", 22},
    {"I2C0_IRQ", 23},
    {"I2C1_IRQ", 24},
    {"RTC_IRQ", 24},
    {"TIMER0_IRQ_0", 0},
    {"TIMER0_IRQ_1", 1},
    {"TIMER0_IRQ_2", 2},
    {"TIMER0_IRQ_3", 3},
    {"TIMER1_IRQ_0", 4},
    {"TIMER1_IRQ_1", 5},
    {"TIMER1_IRQ_2", 6},
    {"TIMER1_IRQ_3", 7},
    {"PWM_IRQ_WRAP_0", 8},
    {"PWM_IRQ_WRAP_1", 9},
    {"2350_DMA_IRQ_0", 10},
    {"2350_DMA_IRQ_1", 11},
    {"DMA_IRQ_2", 12},
    {"DMA_IRQ_3", 13},
    {"2350_USBCTRL_IRQ", 14},
    {"2350_PIO0_IRQ_0", 15},
    {"2350_PIO0_IRQ_1", 16},
    {"2350_PIO1_IRQ_0", 17},
    {"2350_PIO1_IRQ_1", 18},
    {"PIO2_IRQ_0", 19},
    {"PIO2_IRQ_1", 20},
    {"2350_IO_IRQ_BANK0", 21},
    {"IO_IRQ_BANK0_NS", 22},
    {"2350_IO_IRQ_QSPI", 23},
    {"IO_IRQ_QSPI_NS", 24},
    {"SIO_IRQ_FIFO", 25},
    {"SIO_IRQ_BELL", 26},
    {"SIO_IRQ_FIFO_NS", 27},
    {"SIO_IRQ_BELL_NS", 28},
    {"SIO_IRQ_MTIMECMP", 29},
    {"2350_CLOCKS_IRQ", 30},
    {"2350_SPI0_IRQ", 31},
    {"2350_SPI1_IRQ", 32},
    {"2350_UART0_IRQ", 33},
    {"2350_UART1_IRQ", 34},
    {"ADC_IRQ_FIFO", 35},
    {"2350_I2C0_IRQ", 36},
    {"2350_I2C1_IRQ", 37},
    {"OTP_IRQ", 38},
    {"TRNG_IRQ", 39},
    {"PROC0_IRQ_CTI", 40},
    {"PROC1_IRQ_CTI", 41},
    {"PLL_SYS_IRQ", 42},
    {"PLL_USB_IRQ", 43},
    {"POWMAN_IRQ_POW", 44},
    {"POWMAN_IRQ_TIMER", 45},
    {"SPAREIRQ_IRQ_0", 46},
    {"SPAREIRQ_IRQ_1", 47},
    {"SPAREIRQ_IRQ_2", 48},
    {"SPAREIRQ_IRQ_3", 49},
    {"SPAREIRQ_IRQ_4", 50},
    {"SPAREIRQ_IRQ_5", 51}
};

TestSystem *self(void)
{
    static TestSystem ts;
    static bool firstTime = true; // the first time self() is called there are no threads so this is safe
    if (firstTime)
    {
        firstTime = false;

        int minp = sched_get_priority_min(SCHED_FIFO);
        ts.mainAndSecondaryPri_ = minp;

        struct sched_param sp;
        int policy;
        ts.mainThread = pthread_self();
        assert(pthread_getschedparam(ts.mainThread, &policy, &sp) == 0);
        sp.sched_priority = minp;
#ifdef __clang__
        assert(pthread_setschedparam(ts.mainThread, SCHED_FIFO, &sp) == 0);
#endif
        assert(pthread_mutex_init(&ts.expected_.mutex_, 0) == 0);
        assert(pthread_mutex_init(&ts.memory_.mutex_, 0) == 0);
//        assert(pthread_mutex_init(&ts.interruptThreads_.mutex_, 0) == 0);

        (void)sem_unlink("/yargmainsync");
        ts.mainSync_ = sem_open("/yargmainsync", O_CREAT | O_EXCL, S_IRUSR | S_IWUSR, 0);
        assert(ts.mainSync_ != SEM_FAILED);
        (void)sem_unlink("/yargsecondarysync");
        ts.secondarySync_ = sem_open("/yargsecondarysync", O_CREAT | O_EXCL, S_IRUSR | S_IWUSR, 0);
        assert(ts.secondarySync_ != SEM_FAILED);

        for (int i = 0; i< 4; i++)
        {
            TsInterruptThread *t = &ts.interruptThreads_.t_[i];

            assert(pthread_mutex_init(&t->mutex_, 0) == 0);
            char name[9];
            snprintf(name, 9, "/yargit%d", i);
            (void)sem_unlink(name);
            t->s_ = sem_open(name, O_CREAT | O_EXCL, S_IRUSR | S_IWUSR, 0);
            assert(t->s_ != SEM_FAILED);
            assert(pthread_create(&t->t_, 0, simulateInterruptPriority, (void*)(uintptr_t)i) == 0);
            assert(sem_post(t->s_) == 0); // set t->state to Idle
        }
        assert(pthread_mutex_init(&ts.logMutex_, 0) == 0);
    }
    return (TestSystem *)&ts;
}

// use on VM shutdown, to account for all memory allocated in the VM.
void ts_end_session(void) {
    TestSystem *ts = self();
    assert(pthread_self() == ts->mainThread);

    int eee;
    do
    {
        eee = sem_trywait(ts->mainSync_);
        assert(eee == -1 || eee == 0);
    } while (eee != -1);

    TsInterruptThreads *tsi = &ts->interruptThreads_;
    int numberOfRunningThreads = 0;
    for (int i = 4; i >= 0; i--)
    {
        TsInterruptThread *priorityThread = &tsi->t_[i];
        assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
        if (priorityThread->state_ != TsitKilled && priorityThread->state_ != TsitDead) {
            priorityThread->state_ = TsitKilled;
            int e = sem_post(priorityThread->s_);
            if (e == 0) {
                numberOfRunningThreads++;
            }
        }
        assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
    }

    for (int i = 0; i < numberOfRunningThreads; i++) {
        int e = sem_wait(ts->mainSync_);
        if (e != 0) {
            e=e;
        }
    }

    assert(pthread_mutex_destroy(&ts->logMutex_) == 0);

    for (int i = 0; i < 4; i++)
    {
        TsInterruptThread *priorityThread = &tsi->t_[i];
        assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
        assert(priorityThread->state_ == TsitDead);
        assert(sem_close(priorityThread->s_) == 0);
        assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
        char name[9];
        snprintf(name, 9, "/yargit%d", i);
        assert(sem_unlink(name) == 0);
        assert(pthread_mutex_destroy(&priorityThread->mutex_) == 0);
        (void)pthread_join(priorityThread->t_, 0);
    }

    assert(sem_close(ts->mainSync_) == 0);
    assert(sem_close(ts->secondarySync_) == 0);
    assert(sem_unlink("/yargmainsync") == 0);
    assert(sem_unlink("/yargsecondarysync") == 0);

    assert(pthread_mutex_destroy(&ts->expected_.mutex_) == 0);
    assert(pthread_mutex_destroy(&ts->memory_.mutex_) == 0);

    for (int i = 0; i < 4; i++)
    {
        TsInterruptThread *priorityThread = &tsi->t_[i];
        for (TsHandler *h = priorityThread->handlers_; h != 0;)
        {
            TsHandler *next = h->next_;
            vm_free(h);
            h = next;
        }
    }

    for (size_t i = 0; i < ts->log_.n_; i++)
    {
        vm_free(ts->log_.i_[i]);
    }
    vm_free(ts->log_.i_);

    vm_free(ts->expected_.i_);
    vm_free(ts->memory_.i_);
}

size_t tsRead(size_t address)
{
    return sRead(address);
}

void tsWrite(size_t address, size_t value)
{
    sWrite(address, value);
}

void tsAddInterruptHandler(uint32_t intId, void (*address)(void), uint32_t priority)
{
    addInterruptHandler(intId, address, priority);
}

void tsRemoveInterruptHandler(uint32_t intId, void (*address)(void))
{
    removeInterruptHandler(intId, address);
}

static void *runCore(void *entryV) // thread entry
{
    void (*entry)(void);
    entry = entryV;

    TestSystem *ts = self();
#ifdef __clang__
    pthread_setname_np("/yargsecondcore");
#else
    pthread_setname_np(pthread_self(), "/yargsecondcore");
#endif
    pthread_detach(pthread_self()); // don’t join()

    struct sched_param sp;
    int policy = SCHED_FIFO;
    assert(pthread_getschedparam(pthread_self(), &policy, &sp) == 0);
    sp.sched_priority = ts->mainAndSecondaryPri_;
#ifdef __clang__
    assert(pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == 0);
    policy = SCHED_FIFO;
    assert(pthread_getschedparam(pthread_self(), &policy, &sp) == 0);
    assert(policy == SCHED_FIFO);
#endif
    assert(sp.sched_priority == ts->mainAndSecondaryPri_);
    assert(sp.sched_priority <= sched_get_priority_max(SCHED_FIFO));

    entry();
    printf("Secondary Done");
    return 0;
}

void tsAddCore(void entry(void))
{
    TestSystem *ts = self();

#ifdef __clang__
    struct sched_param sp;
    int policy;
    assert(pthread_getschedparam(ts->mainThread, &policy, &sp) == 0);
    assert(policy == SCHED_FIFO);
    sp.sched_priority = ts->mainAndSecondaryPri_;
#endif
    assert(pthread_create(&ts->secondaryThread, 0, runCore, entry) == 0);
}

void *simulateInterruptPriority(void *interruptThreadV) // thread entry
{
    TestSystem *ts = self();
    int i = (int)(uintptr_t)interruptThreadV;
    TsInterruptThread *priorityThread = &ts->interruptThreads_.t_[i];
    char name[9];
    snprintf(name, 9, "/yargit%d", i);
#ifdef __clang__
    (void)pthread_setname_np(name);
#else
    (void)pthread_setname_np(pthread_self(), name);
#endif

    struct sched_param sp;
    int policy = SCHED_FIFO;
    assert(pthread_getschedparam(pthread_self(), &policy, &sp) == 0);
    sp.sched_priority = ts->mainAndSecondaryPri_ + i + 1;
#ifdef __clang__
    assert(pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) == 0);
    policy = SCHED_FIFO;
    assert(pthread_getschedparam(pthread_self(), &policy, &sp) == 0);
    assert(policy == SCHED_FIFO);
#endif
    assert(sp.sched_priority == ts->mainAndSecondaryPri_ + i + 1);
    assert(sp.sched_priority <= sched_get_priority_max(SCHED_FIFO));

    while (1)
    {
        assert(sem_wait(priorityThread->s_) == 0);
        assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
        switch (priorityThread->state_)
        {
        case TsitInstalling:
            priorityThread->state_ = TsitIdle;
            assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
            continue;
        case TsitIdle:
            assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
            continue;
        case TsitReady:
            assert(!"unexpected sem_post() in TsitReady");
            assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
            continue;
        case TsitRunning1:
            // execute all handlers in priority order for the triggered interrupt
            break;
        case TsitRunningSync:
            // execute all handlers in priority order for each triggered interrupt
            break;
        case TsitKilled:
            priorityThread->state_ = TsitDead;
            assert(sem_post(ts->mainSync_) == 0);
            assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
            return 0;
        case TsitDead:
            assert(!"unexpected sem_post() in TsitDead");
            return 0;
        }

        int numberOfHandlersRun = 0;
        while (1)
        {
            TsHandler *h;
            for (h = priorityThread->handlers_; h != 0; h = h->next_)
            {
                bool ready = h->ready_ > 0 && priorityThread->state_ == TsitRunningSync || h->immediate_ > 0;
                if (ready)
                {
                    break;
                }
            }
            if (h == 0)
            {
                break;
            }
            else
            {
                numberOfHandlersRun++;
                assert(h->ready_ + h->immediate_ > 0);
                assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
                h->isr_();
                assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
                if (h->immediate_ > 0)
                {
                    h->immediate_--;
                }
                else
                {
                    assert(priorityThread->state_ == TsitRunningSync);
                    h->ready_--;
                }
                assert(h->ready_ >= 0 && h->immediate_ >= 0);
            }
        }
        if (priorityThread->state_ == TsitRunningSync)
        {
            // kick off lower priority thread
            if (i > 0)
            {
                TsInterruptThread *nextThread = &ts->interruptThreads_.t_[i - 1];
                assert(pthread_mutex_lock(&nextThread->mutex_) == 0);
                nextThread->state_ = TsitRunningSync;
                assert(sem_post(nextThread->s_) == 0);
                assert(pthread_mutex_unlock(&nextThread->mutex_) == 0);
            }
            else
            {
                assert(sem_post(ts->mainSync_) == 0); // todo use the correct semaphore
            }
        }
        priorityThread->state_ = TsitIdle;
        assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
    }
}

// system under test interface
size_t sRead(size_t address)
{
    TestSystem *ts = self();

    bool writtenOrSet = false;
    size_t valueWrittenOrSet;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        for (int i = 0; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                writtenOrSet = true;
                valueWrittenOrSet = ts->memory_.i_[i].value_;
                break;
            }
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }
    if (writtenOrSet)
    {
        bool read = false;
        int i = 0;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
            for (; i < ts->expected_.n_; i++)
            {
                if (ts->expected_.i_[i].operation_ == TsExpectedRead &&
                    ts->expected_.i_[i].address_ == address &&
                    ts->expected_.i_[i].value_ == valueWrittenOrSet)
                {
                    read = true;
                    break;
                }
            }
            if (read)
            {
                for (i++; i < ts->expected_.n_; i++)
                {
                    ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                }
                ts->expected_.n_--;
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
        }
        if (!read)
        {
            i = 0;
            {
                EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
                for (; i < ts->expected_.n_; i++)
                {
                    if (ts->expected_.i_[i].operation_ == TsExpectedReadAny && ts->expected_.i_[i].address_ == address)
                    {
                        read = true;
                        break;
                    }
                }
                if (read)
                {
                    for (i++; i < ts->expected_.n_; i++)
                    {
                        ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                    }
                    ts->expected_.n_--;
                }
                EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
            }
        }
        if (!read)
        {
            tslog("missing test_read(0x%06x);", address);
        }
    }
    else
    {
        if (address == 0xd0000000)
        {
            pthread_t self = pthread_self();
            if (self == ts->mainThread)
            {
                valueWrittenOrSet = 1;
            }
            else if (self == ts->secondaryThread)
            {
                valueWrittenOrSet = 2;
            }
            else if (self == ts->interruptThreads_.t_[0].t_)
            {
                valueWrittenOrSet = 10;
            }
            else if (self == ts->interruptThreads_.t_[1].t_)
            {
                valueWrittenOrSet = 11;
            }
            else if (self == ts->interruptThreads_.t_[2].t_)
            {
                valueWrittenOrSet = 12;
            }
            else if (self == ts->interruptThreads_.t_[3].t_)
            {
                valueWrittenOrSet = 13;
            }
            else
            {
                valueWrittenOrSet = 0; // does it matter what cpu scheduled it? // todo maybe yes
            }
        }
        else
        {
            tslog("missing poke/test_set 0x%06x", address);
            valueWrittenOrSet = 0xa5a5a5u;
        }
    }
    return valueWrittenOrSet;
}
    
void sWrite(size_t address, size_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        int i = 0;
        for (; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                ts->memory_.i_[i].value_ = value;
                break;
            }
        }
        extend(&ts->memory_, sizeof ts->memory_.i_[0]);
        ts->memory_.i_[ts->memory_.n_++] = (struct TsMemoryItem){address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }

    bool written = false;
    int i = 0;
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        for (; i < ts->expected_.n_; i++)
        {
            if (ts->expected_.i_[i].operation_ == TsExpectedWrite &&
                ts->expected_.i_[i].address_ == address &&
                ts->expected_.i_[i].value_ == value)
            {
                written = true;
                break;
            }
        }
        if (written)
        {
            for (i++; i < ts->expected_.n_; i++)
            {
                ts->expected_.i_[i - 1] = ts->expected_.i_[i];
            }
            ts->expected_.n_--;
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
    if (!written)
    {
        i = 0;
        {
            EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
            for (; i < ts->expected_.n_; i++)
            {
                if (ts->expected_.i_[i].operation_ == TsExpectedWriteAny && ts->expected_.i_[i].address_ == address)
                {
                    written = true;
                    break;
                }
            }
            if (written)
            {
                for (i++; i < ts->expected_.n_; i++)
                {
                    ts->expected_.i_[i - 1] = ts->expected_.i_[i];
                }
                ts->expected_.n_--;
            }
            EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
        }
    }
    if (!written)
    {
        tslog("missing test_write(0x%06x, %u);", address, value);
    }
}

void addInterruptHandler(uint32_t intId, void (*address)(void), uint32_t priority)
{
    TestSystem *ts = self();

    for (TsInterruptThread *priorityThread = ts->interruptThreads_.t_; priorityThread < &ts->interruptThreads_.t_[4]; priorityThread++)
    {
        for (TsHandler *h = priorityThread->handlers_; h != 0; h = h->next_)
        {
            if (h->isr_ == address && h->interruptNumber_ == intId)
            {
                tslog("missing irq_remove_handler(%u, );", intId);
                return;
            }
        }
    }

    uint8_t threadPriority = (uint8_t)(priority >> 8u);
    assert(threadPriority < 4u);
    uint8_t handlerPriority = (uint8_t)(priority & 0xffu);

    TsHandler *newHandler = vm_allocate(sizeof (TsHandler));
    newHandler->queuePriority_ = handlerPriority;
    newHandler->isr_ = address;
    newHandler->interruptNumber_ = intId;
    newHandler->ready_ = 0;
    newHandler->immediate_ = 0;
    newHandler->next_ = 0;

    TsInterruptThread *priorityThread = &ts->interruptThreads_.t_[threadPriority];
    assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
    if (priorityThread->handlers_ == 0) {
        priorityThread->handlers_ = newHandler;
    } else {
        TsHandler *h, *p = 0;
        for (h = priorityThread->handlers_; h != 0; h = h->next_)
        {
            if (h->queuePriority_ < handlerPriority)
            {
                newHandler->next_ = h;
                if (p == 0)
                {
                    priorityThread->handlers_ = newHandler;
                }
                else
                {
                    p->next_ = newHandler;
                }
                newHandler->interruptNumber_ = intId;
                newHandler->isr_ = address;
                break;
            }
            p = h;
        }
    }
    assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
}

void removeInterruptHandler(uint32_t intId, void (*address)(void))
{
    TestSystem *ts = self();

    TsHandler **foundPp, *found = 0;
    TsInterruptThread *foundPriorityThread;
    for (TsInterruptThread *priorityThread = ts->interruptThreads_.t_; priorityThread < &ts->interruptThreads_.t_[4]; priorityThread++)
    {
        assert(pthread_mutex_lock(&priorityThread->mutex_) == 0);
        TsHandler **pp = &priorityThread->handlers_;
        bool foundOnThisPriorityQ = false;
        for (TsHandler *h = priorityThread->handlers_; h != 0; h = h->next_)
        {
            if (h->isr_ == address && h->interruptNumber_ == intId)
            {
                assert(found == 0);
                found = h;
                foundPp = pp;
                foundPriorityThread = priorityThread;
                foundOnThisPriorityQ = true;
            }
            pp = &h->next_;
        }
        if (!foundOnThisPriorityQ)
            assert(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
    }
    if (found == 0)
    {
        tslog("missing irq_add_shared_handler(%u, , );", intId);
    }
    else
    {
        *foundPp = found->next_;
        assert(pthread_mutex_unlock(&foundPriorityThread->mutex_) == 0);
        vm_free(found);
    }
}

void tslog(char const *s, ...)
{
    va_list args;
    va_start(args, s);
    int len = vsnprintf((char *)0, 0, s, args);
    va_end(args);

    len++;

    char *newString = vm_allocate(len);
    va_start(args, s);
    (void)vsnprintf(newString, len, s, args);
    va_end(args);

    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->logMutex_) == 0);
        extend(&ts->log_, sizeof ts->log_.i_[0]);
        ts->log_.i_[ts->log_.n_++] = newString;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->logMutex_) == 0);
    }
}

// test code interface
void testIntrinsicsSync(Value *result)
{
    TR_ENTRY;
    TestSystem *ts = self();

    printf("Waiting for interrupts to be simulated - ");
    // trigger interrupts and wait until all are handled
    TsInterruptThread *highestPriorityThread = &ts->interruptThreads_.t_[4 - 1];
        // kick the highest priory thread - it will kick the lower ones
    assert(pthread_mutex_lock(&highestPriorityThread->mutex_) == 0);
    highestPriorityThread->state_ = TsitRunningSync;
    assert(sem_post(highestPriorityThread->s_) == 0);
    assert(pthread_mutex_unlock(&highestPriorityThread->mutex_) == 0);

    assert(sem_wait(ts->mainSync_) == 0); // todo use the correct semaphore
    printf("done\n");
    TR_EXIT(0);

    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        int numUnfulfilledExpectations = ts->expected_.n_;
        if (numUnfulfilledExpectations != 0)
        {
            tslog("%d unfulfilled expectation%s:", numUnfulfilledExpectations, numUnfulfilledExpectations > 1 ? "s" : "");
            //    multiset<tuple<Expected, uint32_t, uint32_t> > expected; // address, value - value == 0 if WriteAny or ReadAny
            for (int i = 0; i < ts->expected_.n_; i++)
            {
                switch (ts->expected_.i_[i].operation_)
                {
                case TsExpectedRead:
                    tslog("test_read(0x%06x, %u);", ts->expected_.i_[i].address_, ts->expected_.i_[i].value_);
                    break;
                case TsExpectedReadAny:
                    tslog("test_read(0x%06x);", ts->expected_.i_[i].address_);
                    break;
                case TsExpectedWrite:
                    tslog("test_write(0x%06x, %u);", ts->expected_.i_[i].address_, ts->expected_.i_[i].value_);
                    break;
                case TsExpectedWriteAny:
                    tslog("test_write(0x%06x);", ts->expected_.i_[i].address_);
                    break;
                default:
                    assert(!"expectations corrupt");
                    break;
                }
            }
        }
        ts->expected_.n_ = 0;
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }

    EXIT_UNLESS(pthread_mutex_lock(&ts->logMutex_) == 0);

    Value resultArrayVal = allocValueArray(ts->log_.n_);

    for (size_t i = 0; i < ts->log_.n_; i++)
    {
        // log entries created with vm_(re)alloc, so we can take ownership.
        ObjString *s = takeString(ts->log_.i_[i], (int)strlen(ts->log_.i_[i]));
        setArrayElement(resultArrayVal, i, STRING_VAL(s));
        vm_object_owned(&s->obj);
        TR_EXIT(2);
    }
    vm_free(ts->log_.i_);
    ts->log_.i_ = NULL;
    ts->log_.n_ = 0;
    ts->log_.e_ = 0;

    EXIT_UNLESS(pthread_mutex_unlock(&ts->logMutex_) == 0);

    *result = resultArrayVal;
}

void testIntrinsicsExpectRead(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedRead, address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectReadAnyValue(size_t address)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedReadAny, address, 0u};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectWrite(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedWrite, address, value};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsExpectWriteAnyValue(size_t address)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->expected_.mutex_) == 0);
        extend(&ts->expected_, sizeof ts->expected_.i_[0]);
        ts->expected_.i_[ts->expected_.n_++] = (struct TsExpectedItem){TsExpectedWriteAny, address, 0u};
        EXIT_UNLESS(pthread_mutex_unlock(&ts->expected_.mutex_) == 0);
    }
}

void testIntrinsicsSetMemory(size_t address, uint32_t value)
{
    TestSystem *ts = self();
    {
        EXIT_UNLESS(pthread_mutex_lock(&ts->memory_.mutex_) == 0);
        int i = 0;
        for (; i < ts->memory_.n_; i++)
        {
            if (ts->memory_.i_[i].address_ == address)
            {
                ts->memory_.i_[i].value_ = value;
                break;
            }
        }
        if (i == ts->memory_.n_)
        {
            extend(&ts->memory_, sizeof ts->memory_.i_[0]);
            ts->memory_.i_[ts->memory_.n_++] = (struct TsMemoryItem){address, value};
        }
        EXIT_UNLESS(pthread_mutex_unlock(&ts->memory_.mutex_) == 0);
    }
}

bool testIntrinsicsTriggerInterrupt(uint32_t intId, bool runImmediately)
{
    TestSystem *ts = self();

    TsInterruptThread *triggeredThread = 0;
    for (TsInterruptThread *priorityThread = ts->interruptThreads_.t_; priorityThread < &ts->interruptThreads_.t_[4]; priorityThread++)
    {
        EXIT_UNLESS(pthread_mutex_lock(&priorityThread->mutex_) == 0);
        for (TsHandler *h = priorityThread->handlers_; h != 0; h = h->next_)
        {
            if (h->interruptNumber_ == intId)
            {
                assert(triggeredThread == 0 || triggeredThread == priorityThread);
                triggeredThread = priorityThread;
                if (runImmediately)
                {
                    h->immediate_++;
                }
                else
                {
                    h->ready_++;
                }
            }
        }
        EXIT_UNLESS(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
        if (triggeredThread == priorityThread && runImmediately)
        {
            EXIT_UNLESS(pthread_mutex_lock(&priorityThread->mutex_) == 0);
            priorityThread->state_ = TsitRunning1;
            EXIT_UNLESS(sem_post(priorityThread->s_) == 0);
            EXIT_UNLESS(pthread_mutex_unlock(&priorityThread->mutex_) == 0);
        }
    }

    if (triggeredThread == 0)
    {
        tslog("missing irq_add_shared_handler(%u, , );", intId);
        return false;
    }
    return true;
}

bool testIntrinsicsTriggerInterruptNamed(char const *s, bool runImmediately)
{
    int i = 0;
    for (; i < sizeof lut / sizeof lut[0]; i++)
    {
        if (strcmp(lut[i].name, s) == 0)
        {
            testIntrinsicsTriggerInterrupt(lut[i].number_, runImmediately);
            break;
        }
    }
    if (i == sizeof lut / sizeof lut[0])
    {
        tslog("Unable to simulate an interrupt named %s", s);
        return false;
    }
    return true;
}

void extend(void *collection, size_t itemSize)
{
    TsExpected *c = (TsExpected *)collection; // or TsMemory, TsLog

    if (c->n_ == c->e_)
    {
        int newSize = c->e_ + 4;
        void *newCollection = vm_reallocate(c->i_, newSize * itemSize);
        c->i_ = newCollection;
        c->e_ = newSize;
    }
}
