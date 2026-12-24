#include "sync_group.h"

#include <stdio.h>
#include <string.h>
#include <assert.h>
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
#include "memory.h"

#include <unistd.h>

typedef struct ObjSyncGroup {
    Obj obj;
    vm_mutex group_lock;
    Value channel_array_val;
    Value result_array_val;
    size_t num_channels;
    SynchOneOf oneOf;
} ObjSyncGroup;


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
    group->result_array_val = allocValueArray(group->num_channels);
    vm_value_owned(&group->result_array_val);

    SynchList **lists = ALLOCATE(SynchList *, group->num_channels);
    for (int i = 0; i < group->num_channels; i++) {
        ObjChannelContainer *ch = AS_CHANNEL(arrayElement(group->channel_array_val, i));
        lists[i] = channelBorrow(ch);
    }

    synchOneOfInit(&group->oneOf, (int)channelArrayType->cardinality, lists);

    vm_free(lists);

    TR_EXIT(0);
    RS_EXIT(1);
    return group;
}

void gc_freeSyncGroup(ObjSyncGroup* group) {
    synchOneOfDestroy(&group->oneOf);
    vm_mutex_deinit(&group->group_lock);
}

void markSyncGroup(ObjSyncGroup* group) {
    markValue(group->channel_array_val);
    markValue(group->result_array_val);
}

int snprintSyncGroup(char *s, int n, ObjSyncGroup const *g) {
    int l = snprintf(s, n, "sync_group{");
    l += snprintValue(s + l, n - l, &g->result_array_val);
    l += snprintf(s + l, n - l, "}");
    return l;
}

ObjString* syncGroupToString(const ObjSyncGroup* group) {
    char buffer[256];
    int l = snprintSyncGroup(buffer, 256, group);
    return copyString(buffer, l);
}
Value receiveSyncGroup(ObjSyncGroup* group) {
    synchOneOfPop(&group->oneOf, &group->result_array_val);
    return group->result_array_val;
}
