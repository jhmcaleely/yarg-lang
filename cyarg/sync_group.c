#include "sync_group.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>
#include <semaphore.h>
#include <errno.h>

#include "common.h"
#include "object_gc.h"
#include "object_gc_impl.h"
#include "value.h"
#include "object.h"
#include "object_gc.h"
#include "channel.h"
#include "yargtype.h"
#include "yargobject.h"
#include "routine.h"
#include "packed_containers.h"

#include <unistd.h>

typedef struct ObjSyncGroup {
    Obj obj;
    vm_mutex group_lock;
    Value channel_array_val;
    Value result_array_val;
    size_t num_channels;
#ifdef CYARG_PTHREADS_SYNC
    sem_t *ready;
    pthread_t waitingHelper[256];
#endif
} ObjSyncGroup;

struct WaitingHelperParam {
    int i;
    ObjSyncGroup *sg;
};
static void *waitingHelperThreadEntry(void *waitingHelperParamV) {
    struct WaitingHelperParam p = *(struct WaitingHelperParam *)waitingHelperParamV;
    char name[26];
    snprintf(name, 26, "/yargsg%p", p.sg);
    pthread_setname_np(name);
    EXIT_UNLESS(sem_post(p.sg->ready) == 0); // newSyncGroup can reuse param now
    ObjChannelContainer *ch = AS_CHANNEL(arrayElement(p.sg->channel_array_val, p.i));
    while (1) {
        EXIT_UNLESS(sem_wait(borrowAccessSemaphore(ch)) == 0);
        EXIT_UNLESS(sem_post(p.sg->ready) == 0);
    }
}

ObjSyncGroup* newSyncGroup(ObjRoutine* routine, Value itemArray) {
    RS_ENTRY;
    TR_ENTRY;
    ObjSyncGroup* group = ALLOCATE_OBJ(ObjSyncGroup, OBJ_SYNCGROUP);
    push(routine, SYNCGROUP_VAL(group));
    vm_object_owned(&group->obj);

    vm_mutex_init(&group->group_lock);

    ObjConcreteYargTypeArray* channelArrayType = (ObjConcreteYargTypeArray*)itemArray.type;
    group->num_channels = channelArrayType->cardinality;

    group->channel_array_val = itemArray;
    group->result_array_val = allocValueArray(group->num_channels);;
    vm_value_owned(&group->result_array_val);

#ifdef CYARG_PTHREADS_SYNC
    char name[26];
    snprintf(name, 26, "/yargsg%p", group);
    (void)sem_unlink(name);
    group->ready = sem_open(name, O_CREAT | O_EXCL, S_IRUSR | S_IWUSR, 0);
    assert(group->ready != SEM_FAILED);
    for (size_t i = 0; i < group->num_channels; i++) {
        struct WaitingHelperParam p;
        p.i = (int)i;
        p.sg = group;
        pthread_create(&group->waitingHelper[i], 0, waitingHelperThreadEntry, &p);
        EXIT_UNLESS(sem_wait(group->ready) == 0);
    }
#endif

    TR_EXIT(0);
    RS_EXIT(1);
    return group;
}

void gc_freeSyncGroup(ObjSyncGroup* group) {
#ifdef CYARG_PTHREADS_SYNC
    (void)sem_close(group->ready);
    char name[26];
    snprintf(name, 26, "/yargsg%p", group);
    (void)sem_unlink(name);
    for (size_t i = 0; i < group->num_channels; i++) {
//        ObjChannelContainer *ch = AS_CHANNEL(arrayElement(group->channel_array_val, i));
        (void)pthread_cancel(group->waitingHelper[i]);
        (void)pthread_join(group->waitingHelper[i], 0); // will hang until all the channels are deleted
    }
#endif
    vm_mutex_deinit(&group->group_lock);
}

void markSyncGroup(ObjSyncGroup* group) {
    markValue(group->channel_array_val);
    markValue(group->result_array_val);
}

ObjString* syncGroupToString(const ObjSyncGroup* group) {
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "sync_group{");
    size_t cursor = strlen(buffer);
    ObjString* resultsStr = valueToString(group->result_array_val);
    snprintf(buffer + cursor, sizeof(buffer) - cursor, "%s", resultsStr->chars);
    vm_object_owned(&resultsStr->obj);
    cursor = strlen(buffer);
    snprintf(buffer + cursor, sizeof(buffer) - cursor, "}");
    return copyString(buffer, (int)strlen(buffer));
}

Value receiveSyncGroup(ObjSyncGroup* group) {
    size_t num_channels = group->num_channels;

#ifdef CYARG_PTHREADS_SYNC
    if (num_channels == 0) goto end;
    EXIT_UNLESS(sem_wait(group->ready) == 0);
    vm_mutex_enter_blocking(&group->group_lock);
    for (size_t i = 0; i < num_channels; i++) {
        ObjChannelContainer *ch = AS_CHANNEL(arrayElement(group->channel_array_val, i));
        Value v = peekChannel(ch);
        if (!IS_NIL(v)) {
            v = collectFromChannel(ch);
        }
        setArrayElement(group->result_array_val, i, v);
    }
    vm_mutex_exit(&group->group_lock);
end:
#else
    bool wait_complete = false;
    while (!wait_complete && num_channels > 0) {
        vm_mutex_enter_blocking(&group->group_lock);
        for (size_t i = 0; i < num_channels; i++) {
            Value channelVal = arrayElement(group->channel_array_val, i);

            Value data = NIL_VAL;
            if (!IS_NIL(channelVal)) {
                data = peekChannel(AS_CHANNEL(channelVal));
                if (!IS_NIL(data)) {
                    data = collectFromChannel(AS_CHANNEL(channelVal));
                }
                vm_value_owned(&channelVal);
            }
            wait_complete |= !IS_NIL(data);
            setArrayElement(group->result_array_val, i, data);
        }
        vm_mutex_exit(&group->group_lock);
    }
#endif
    return group->result_array_val;
}

//vm_mutex* getSyncGroupLock(ObjSyncGroup* group) {
//    return &group->group_lock;
//}
