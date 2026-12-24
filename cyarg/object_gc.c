#include "object_gc.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <stdatomic.h>

#include "common.h"
#include "heap.h"
#include "memory.h"
#include "object_gc.h"
#include "object_gc_impl.h"
#include "debug.h"

#include "yargobject.h"
#include "vmobject.h"
#include "builtin.h"
#include "channel.h"
#include "sync_group.h"

// configuration
#define TEMP_ROOTS_MAX 16
#define FIRST_GC_AT 50 * 1024
#define ALWAYS_GC_ABOVE 100 * 1024
#define GC_HEAP_GROW_FACTOR 2

typedef struct objects {
    vm_mutex* mutex;

    size_t nextGC;
    Obj* objects;

    int numUnowned;

    int grayCount;
    int grayCapacity;
    Obj** grayStack;
} objects;

objects vm_objects; 

static void collectGarbage();

void vm_objects_init(vm_mutex* mutex) {
    memset(&vm_objects, 0, sizeof(vm_objects));
    vm_objects.mutex = mutex;
    vm_objects.nextGC = FIRST_GC_AT;
}

void gc_lock() {
    vm_mutex_enter_blocking(vm_objects.mutex);
}

void gc_unlock() {
    vm_mutex_exit(vm_objects.mutex);
}


void vm_objects_free() {
    printObjects();
    gc_objects_now();
    printObjects();
    Obj* object = vm_objects.objects;
    while (object != NULL) {
        Obj* next = object->next;
        freeObject(object);
        object = next;
    }

    heap_free(vm_objects.grayStack);
    size_t hba = heap_bytes_allocated();
    if (hba != 0)
        printf("LEAK: %zu\n", hba);

}

void gc_register_unowned_object(Obj *object) {
    vm_mutex_enter_blocking(vm_objects.mutex);

    object->next = vm_objects.objects;
    vm_objects.objects = object;
    vm_objects.numUnowned++;

    vm_mutex_exit(vm_objects.mutex);
}

void gc_own_object(Obj const *object) {
    vm_mutex_enter_blocking(vm_objects.mutex);

    if (object != 0 && !object->isOwned) {
        vm_objects.numUnowned--;
        ((Obj *)object)->isOwned = true;
    }
    vm_mutex_exit(vm_objects.mutex);
}

size_t gcUnownedCount(void) {
    size_t c = 0;
    vm_mutex_enter_blocking(vm_objects.mutex);
    assert(vm_objects.numUnowned >= 0);
    c = (size_t)vm_objects.numUnowned;
    vm_mutex_exit(vm_objects.mutex);
    return c;
}

void pinObj(Obj* object) {
    ; // currently a nop.
}

void gc_objects(size_t newSize) {
    size_t before = heap_bytes_allocated();
#ifdef DEBUG_STRESS_GC
    collectGarbage();
#else
    if (before + newSize > vm_objects.nextGC) {
        collectGarbage();
    }
#endif
    size_t after = heap_bytes_allocated();
    (void)before;(void)after;
}

void gc_objects_now(void) {
    size_t before = heap_bytes_allocated();

    gc_lock();
    collectGarbage();
    gc_unlock();

    size_t after = heap_bytes_allocated();
    (void)before;(void)after;
}

void markObject(Obj* object) {
    assert(((uintptr_t) object & 7) == 0);
    if (object == NULL) return;
    if (object->isMarked) return;

#ifdef DEBUG_LOG_GC
    PRINTERR("%p mark ", (void*)object);
    printObj(object);
    PRINTERR("\n");
#endif

    object->isMarked = true;

    if (vm_objects.grayCapacity < vm_objects.grayCount + 1) {
        vm_objects.grayCapacity = GROW_CAPACITY(vm_objects.grayCapacity);
        vm_objects.grayStack = (Obj**)heap_reallocate(vm_objects.grayStack, sizeof(Obj*) * vm_objects.grayCapacity);

        if (vm_objects.grayStack == NULL) fatalVMError("Failed to allocate gray stack.");
    }

    vm_objects.grayStack[vm_objects.grayCount++] = object;
}

void markValue(Value value) {
    if (isObjValue(value)) {
        markObject(value.as.obj);
    }
    else if (IS_BIG_INT(value)) {
        markObject((Obj *)AS_OBJINT(value));
    }
    markObject((Obj*)value.type);
}

void gc_free(void* ptr) {
    heap_free(ptr);
}

static void markRoots() {
    // ensure partially constructed objects are not deleted
    Obj *i = vm_objects.objects;
    while (i != 0) {
        markObject(i);
        i = i->next;
    }

    markVMRoots();
    markCompilerRoots();
}

static void traceReferences(void) {
    while (vm_objects.grayCount > 0) {
        Obj* object = vm_objects.grayStack[--vm_objects.grayCount];
        assert(((uintptr_t) object & 7) == 0);
        blackenObject(object);
    }
}

static void sweep(void) {
    Obj* previous = NULL;
    Obj* object = vm_objects.objects;
    while (object != NULL) {
        if (object->isOwned) {
            if (object->isMarked) {
                object->isMarked = false;
                previous = object;
                object = object->next;
            } else {
                Obj* unreached = object;
                object = object->next;
                if (previous != NULL) {
                    previous->next = object;
                } else {
                    vm_objects.objects = object;
                }

                assert(unreached->isOwned);
                freeObject(unreached);
            }
        } else {
            previous = object;
            object = object->next;
        }
    }
}

static atomic_bool collectGarbageCollecting = false;
static void collectGarbage() {
    bool expecting = false;
    bool free = atomic_compare_exchange_strong(&collectGarbageCollecting, &expecting, true);
    if (!free) return;
#ifdef DEBUG_LOG_GC
    FPRINTMSG(stderr, "-- gc begin\n");
    heap_log_diagnostics();
    size_t before = heap_bytes_allocated();
#endif
    size_t before = heap_bytes_allocated();

    if (!heap_invariant()) {
        fatalVMError("heap invariants do not hold as gc starts");
    }

    markRoots();
//    printf("Grey size %d\n", vm_objects.grayCount);
    traceReferences();
    vmRemoveUnmarkedRoots();
    sweep();

    size_t after = heap_bytes_allocated();

    size_t candidateGC = after * GC_HEAP_GROW_FACTOR;
    vm_objects.nextGC = candidateGC > ALWAYS_GC_ABOVE ? ALWAYS_GC_ABOVE : candidateGC;

#ifdef DEBUG_LOG_GC
    FPRINTMSG(stderr, "-- gc end\n");
    FPRINTMSG(stderr, "   collected %zu bytes (from %zu to %zu) next at %zu\n",
             before - after, before, after,
             vm_objects.nextGC);
#endif
    atomic_store(&collectGarbageCollecting, false);
}

void printObjects() { // todo - not much use as fprintObj() needs vm_objects.mutex
    PRINTERR("=== Objects ===\n");
    Obj* object = vm_objects.objects;
    size_t count = 0;
    while (object != NULL) {
        char b[512];
        snprintObj(b, 512, object);
        PRINTERR("%s%s %p %s %zu\n", object->isOwned ? "G" : "U", object->isMarked ? "M" : "U", object, b, heap_size_allocated(object));
        object = object->next;
        count++;
    }
    PRINTERR("=== End Objects (%zu, %d) ===\n", count, vm_objects.numUnowned);
}
