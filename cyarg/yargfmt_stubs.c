#include "common.h"
#include "yargobject.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

void markCompilerRoots(void) {
}

void vmRemoveUnmarkedRoots(void) {
}

typedef struct ObjChannelContainer ObjChannelContainer;
void markChannel(ObjChannelContainer* channel) {
    assert(!"markChannel not implemented");
}

void gc_freeChannelObject(ObjChannelContainer* channel) {
    assert(!"gc_freeChannelObject not implemented");
}

typedef struct ObjSyncGroup ObjSyncGroup;
void gc_freeSyncGroup(ObjSyncGroup* sync_group) {
    assert(!"gc_freeSyncGroup not implemented");
}

void markSyncGroup(ObjSyncGroup* sync_group) {
    assert(!"markSyncGroup not implemented");
}

ObjString* syncGroupToString(const ObjSyncGroup* group) {
    assert(!"syncGroupToString not implemented");
    return NULL;
}

typedef struct ObjBuiltin ObjBuiltin;
ObjString* builtinToString(const ObjBuiltin* builtin) {
    assert(!"builtinToString not implemented");
    return NULL;
}

typedef struct ObjChannelContainer ObjChannelContainer;
ObjString* channelToString(const ObjChannelContainer* channel) {
    assert(!"channelToString not implemented");
    return NULL;
}

ObjString* routineToString(Value routineVal) {
    assert(!"routineToString not implemented");
    return NULL;
}
