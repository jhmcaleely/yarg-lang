#ifndef cyarg_vm_mutex_h
#define cyarg_vm_mutex_h

#include "synch.h"

/* vm_mutex
 * 
 * In order to support Yarg's concurrency model, we need a mutex.
 *
 * The mutex is not recursively enterable.
 *
 */

typedef SynchMutex vm_mutex;

// provide an optional name, to assist with platform specific
// resource assignment
void vm_mutex_init_fixed(vm_mutex* cs, const char* name);
void vm_mutex_init(vm_mutex* cs);

void vm_mutex_deinit(vm_mutex* cs);
void vm_mutex_enter_blocking(vm_mutex* cs);
void vm_mutex_exit(vm_mutex* cs);

#endif
