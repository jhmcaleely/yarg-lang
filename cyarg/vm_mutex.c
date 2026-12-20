#include "vm_mutex.h"
#include "common.h"

#include <stdio.h>

void vm_mutex_init_fixed(vm_mutex* cs, const char* name) {
    synchMutexInit(cs);
}

void vm_mutex_init(vm_mutex* cs) {
    synchMutexInit(cs);
}

void vm_mutex_deinit(vm_mutex* cs) {
}

void vm_mutex_enter_blocking(vm_mutex* cs) {
    synchMutexLock(cs);
}

void vm_mutex_exit(vm_mutex* cs) {
    synchMutexUnlock(cs);
}
