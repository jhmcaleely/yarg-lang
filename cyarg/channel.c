#include "channel.h"

#include "common.h"
#include "object.h"
#include "object_gc_impl.h"
#include "vm.h"
#include "debug.h"
#include "yargtype.h"
#include "sync_group.h"
#include "vm_mutex.h"
#include "synch.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct ObjChannelContainer {
    Obj obj;
    vm_mutex lock; // todo optimise read and write locks
    SynchList list;
} ObjChannelContainer;

ObjChannelContainer* newChannel(ObjRoutine* routine, size_t capacity) {
    RS_ENTRY;
    TR_ENTRY;
    ObjChannelContainer* channel = ALLOCATE_OBJ(ObjChannelContainer, OBJ_CHANNELCONTAINER);
    push(routine, IMPL_OBJ_VAL(channel));
    vm_object_owned(&channel->obj);

    vm_mutex_init(&channel->lock);
    synchListInit(&channel->list, (int)capacity, (int)sizeof (Value));
    
    TR_EXIT(0);
    RS_EXIT(1);
    return channel;
}

void gc_freeChannelObject(ObjChannelContainer* channel) {
    vm_mutex_deinit(&channel->lock);
}

void markChannel(ObjChannelContainer* channel) {
    synchMutexLock(&channel->lock);
    for (void *i = synchListFront(&channel->list); i != 0; i = synchListNext(&channel->list, i)) {
        markValue(*(Value *)i);
    }
    synchMutexUnlock(&channel->lock);
}

int snprintChannel(char *s, int n, ObjChannelContainer const *cc) {
    int l = snprintf(s, n, "channel{");
    for (void *i = synchListFront(&cc->list); i != 0;) {
        l += snprintValue(s + l, n - l, (Value *)i);
        i = synchListNext(&cc->list, i);
        if (i != 0) {
            l += snprintf(s + l, n - l, ", ");
        }
    }
    l += snprintf(s + l, n - l, ", ");
    snprintf(s + l, n - l, "}");
    return l;
}

ObjString* channelToString(const ObjChannelContainer* channel) {
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "channel{");
    size_t string_cursor = strlen(buffer);
    for (void *i = synchListFront(&channel->list); i != 0;) {
        ObjString* valueStr = valueToString(*(Value *)i);
        snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "%s", valueStr->chars);
        vm_object_owned(&valueStr->obj);
        string_cursor = strlen(buffer);
        i = synchListNext(&channel->list, i);
        if (i != 0) {
            snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, ", ");
        }
    }
    snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "}");
    return copyString(buffer, (int)strlen(buffer));
}

void sendChannel(ObjChannelContainer* channel, Value data) {
    synchMutexLock(&channel->lock);
    synchListPushBack(&channel->list, &channel->lock, &data);
    synchMutexUnlock(&channel->lock);
}

Value collectFromChannel(ObjChannelContainer* channel) {
    synchMutexLock(&channel->lock);
    Value result;
    bool success = synchListTryPopFront(&channel->list, &result);
    synchMutexUnlock(&channel->lock);

    return success ? result : NIL_VAL;
}

Value receiveChannel(ObjChannelContainer* channel) {
    Value result;
    synchMutexLock(&channel->lock);
    synchListPopFront(&channel->list, &channel->lock, &result);
    synchMutexUnlock(&channel->lock);
    return result;
}

bool shareChannel(ObjChannelContainer* channel, Value data) {
    synchMutexLock(&channel->lock);
    bool success = synchListTryPushBack(&channel->list, &data);
    synchMutexUnlock(&channel->lock);
    return !success; // overflow
}

Value peekChannel(ObjChannelContainer* channel) {
    synchMutexLock(&channel->lock);
    Value *v = synchListFront(&channel->list);
    Value result = v == 0 ? NIL_VAL : *v;
    synchMutexUnlock(&channel->lock);

    return result;
}

SynchList *channelBorrow(ObjChannelContainer* channel) {
    // todo mark as borrowed so that receives return errors?
    return &channel->list;
}
