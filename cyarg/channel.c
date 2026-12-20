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
    vm_mutex lock; // todo read and write lock
    bool overflow;
    SynchList access;
} ObjChannelContainer;

ObjChannelContainer* newChannel(ObjRoutine* routine, size_t capacity) {
    RS_ENTRY;
    TR_ENTRY;
    ObjChannelContainer* channel = ALLOCATE_OBJ(ObjChannelContainer, OBJ_CHANNELCONTAINER);
    push(routine, IMPL_OBJ_VAL(channel));
    vm_object_owned(&channel->obj);
    channel->overflow = false;

    vm_mutex_init(&channel->lock);

    synchListInit(&channel->access, (int)capacity, (int)sizeof (Value));
    TR_EXIT(0);
    RS_EXIT(1);
    return channel;
}

void gc_freeChannelObject(ObjChannelContainer* channel) {
    vm_mutex_deinit(&channel->lock);
}

static void channelMutexEnter(ObjChannelContainer* channel) {
    vm_mutex_enter_blocking(&channel->lock);
}

static void channelMutexLeave(ObjChannelContainer* channel) {
    vm_mutex_exit(&channel->lock);
}

void markChannel(ObjChannelContainer* channel) {
    channelMutexEnter((ObjChannelContainer*)channel);
    for (void *i = synchListFront(&channel->access); i != 0; i = synchListNext(&channel->access, i)) {
        markValue(*(Value *)i);
    }
    channelMutexLeave((ObjChannelContainer*)channel);
}

ObjString* channelToString(const ObjChannelContainer* channel) {
    char buffer[256];
    snprintf(buffer, sizeof(buffer), "channel{");
    size_t string_cursor = strlen(buffer);
    for (void *i = synchListFront(&channel->access); i != 0;) {
        ObjString* valueStr = valueToString(*(Value *)i);
        snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "%s", valueStr->chars);
        vm_object_owned(&valueStr->obj);
        string_cursor = strlen(buffer);
        i = synchListNext(&channel->access, i);
        if (i != 0) {
            snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, ", ");
        }
    }
    snprintf(buffer + string_cursor, sizeof(buffer) - string_cursor, "}");
    return copyString(buffer, (int)strlen(buffer));
}

void sendChannel(ObjChannelContainer* channel, Value data) {
    bool success = synchListTryPushBack(&channel->access, &data);
    if (!success) {
        channel->overflow = true;
    }
}

Value collectFromChannel(ObjChannelContainer* channel) {
    Value result = NIL_VAL;

    channelMutexEnter(channel);
    bool success = synchListTryPopFront(&channel->access, &result);
    channelMutexLeave(channel);

    return result;
}

Value receiveChannel(ObjChannelContainer* channel) {
    Value result;
    synchListPopFront(&channel->access, &result);
    return result;
}

bool shareChannel(ObjChannelContainer* channel, Value data) {
    bool success = synchListTryPushBack(&channel->access, &data);
    if (!success) {
        channel->overflow = true;
    }
    return channel->overflow;
}

Value peekChannel(ObjChannelContainer* channel) {
    Value result = NIL_VAL;

    channelMutexEnter((ObjChannelContainer*)channel);
    void *v = synchListFront(&channel->access);
    channelMutexLeave((ObjChannelContainer*)channel);

    return v == 0 ? NIL_VAL : *(Value *)v;
}

SynchList *borrowAccessSemaphore(ObjChannelContainer* channel) {
    return &channel->access;
}
