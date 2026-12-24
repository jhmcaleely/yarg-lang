#ifndef cyarg_channel_h
#define cyarg_channel_h

#include "value.h"

typedef struct ObjChannelContainer ObjChannelContainer;
typedef struct ObjString ObjString;
typedef struct ObjRoutine ObjRoutine;
typedef struct SynchList SynchList;

ObjChannelContainer* newChannel(ObjRoutine* routine, size_t capacity);

int snprintChannel(char *, int, ObjChannelContainer const *);
ObjString* channelToString(const ObjChannelContainer* channel);

void sendChannel(ObjChannelContainer* channel, Value data);
Value receiveChannel(ObjChannelContainer* channel);
Value peekChannel(ObjChannelContainer* channel);
bool shareChannel(ObjChannelContainer* channel, Value data);

Value collectFromChannel(ObjChannelContainer* channel);
SynchList *channelBorrow(ObjChannelContainer* channel);

#endif
