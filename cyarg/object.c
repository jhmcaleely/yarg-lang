#include "object.h"

#include "common.h"
#include "memory.h"
#include "object_gc.h"

#include "yargobject.h"
#include "vmobject.h"
#include "builtin.h"
#include "channel.h"
#include "sync_group.h"
#include "objroutine.h"

#include <string.h>

Obj* vm_object_alloc(size_t size, ObjType type) {
    Obj* object = (Obj*)vm_allocate(size);
    memset(object, 0, size);
    object->type = type;

    gc_register_unowned_object(object);

#ifdef DEBUG_LOG_GC
    PRINTERR("%p allocate %zu for %d\n", (void*)object, size, type);
#endif

    return object;
}

void vm_value_owned(Value const *v) {
    if (isObjValue(*v)) {
        gc_own_object(v->as.obj);
    }
    else if (IS_BIG_INT(*v)) {
        gc_own_object(&AS_BIG_SMALL_INT(*v).objInt_->obj);
    }
    if (v->type != 0) {
        gc_own_object(&v->type->obj);
    }
}

int snprintObj(char *s, int n, const Obj* o) {
    switch (o->type) {
    case OBJ_BOUND_METHOD:
        return snprintFunction(s, n, ((const ObjBoundMethod *)o)->method->function);
    case OBJ_CLASS:
        return snprintf(s, n, "Class %s", ((const ObjClass*)o)->name->chars);
        break;
    case OBJ_CLOSURE:
        return snprintFunction(s, n, ((const ObjClosure *)o)->function);
    case OBJ_FUNCTION:
        return snprintFunction(s, n, (const ObjFunction *)o);
    case OBJ_INSTANCE:
        return snprintf(s, n, "%s instance", ((const ObjInstance *)o)->klass->name->chars);
    case OBJ_NATIVE:
        return snprintf(s, n, "native %p", ((const ObjNative *)o)->function);
    case OBJ_BUILTIN:
        return snprintBuiltin(s, n, (const ObjBuiltin *)o);
    case OBJ_CHANNELCONTAINER:
        return snprintChannel(s, n, (const ObjChannelContainer *)o);
    case OBJ_SYNCGROUP:
        return snprintSyncGroup(s, n, (const ObjSyncGroup*)o);
    case OBJ_STRING:
        return snprintf(s, n, "%s", ((const ObjString*)o)->chars);
    case OBJ_UPVALUE:
        return snprintf(s, n, "upvalue %p", (const ObjUpvalue*)o);
    case OBJ_YARGTYPE:
    case OBJ_YARGTYPE_ARRAY:
    case OBJ_YARGTYPE_STRUCT:
    case OBJ_YARGTYPE_MAP:
        return snprintType(s, n, (const ObjConcreteYargType*)o);
    case OBJ_INT: {
        const ObjInt* intObj = (const ObjInt *)o;
        char sb[INT_STRLEN_FOR_INT254];
        char const* i = int_to_s(&intObj->bigInt, sb, INT_STRLEN_FOR_INT254);
        strncpy(s, i, n);
        return (int)strlen(sb);
    }
    case OBJ_MAP:
        return snprintMap(s, n, (const ObjMap*)o);
#ifndef NDEBUG
    case OBJ_ROUTINE:
        return snprintFunction(s, n, ((ObjRoutine const *)o)->entryFunction->function);
    case OBJ_UNOWNED_PACKEDCONTAINER:
        return snprintf(s, n, "OBJ_UNOWNED_PACKEDCONTAINER");
    case OBJ_PACKEDCONTAINER:
        return snprintf(s, n, "OBJ_PACKEDCONTAINER");
    case OBJ_PACKEDSTORAGE:
        return snprintf(s, n, "OBJ_PACKEDSTORAGE");
    case OBJ_YARGTYPE_POINTER:
        return snprintf(s, n, "OBJ_YARGTYPE_POINTER");
    case OBJ_STACKSLICE:
        return snprintf(s, n, "OBJ_STACKSLICE");
    case OBJ_AST:
        return snprintf(s, n, "OBJ_AST");
    case OBJ_PLACEALIAS:
        return snprintf(s, n, "OBJ_PLACEALIAS");
    case OBJ_SCANNER:
        return snprintf(s, n, "OBJ_SCANNER");
    case OBJ_PARSER:
        return snprintf(s, n, "OBJ_PARSER");
    case OBJ_STMT_EXPRESSION:
        return snprintf(s, n, "OBJ_STMT_EXPRESSION");
    case OBJ_STMT_PRINT:
        return snprintf(s, n, "OBJ_STMT_PRINT");
    case OBJ_STMT_POKE:
        return snprintf(s, n, "OBJ_STMT_POKE");
    case OBJ_STMT_ERROR:
        return snprintf(s, n, "OBJ_STMT_ERROR");
    case OBJ_STMT_VARDECLARATION:
        return snprintf(s, n, "OBJ_STMT_VARDECLARATION");
    case OBJ_STMT_FIELDDECLARATION:
        return snprintf(s, n, "OBJ_STMT_FIELDDECLARATION");
    case OBJ_STMT_PLACEDECLARATION:
        return snprintf(s, n, "OBJ_STMT_PLACEDECLARATION");
    case OBJ_STMT_BLOCK:
        return snprintf(s, n, "OBJ_STMT_BLOCK");
    case OBJ_STMT_IF:
        return snprintf(s, n, "OBJ_STMT_IF");
    case OBJ_STMT_FUNDECLARATION:
        return snprintf(s, n, "OBJ_STMT_FUNDECLARATION");
    case OBJ_STMT_WHILE:
        return snprintf(s, n, "OBJ_STMT_WHILE");
    case OBJ_STMT_RETURN:
        return snprintf(s, n, "OBJ_STMT_RETURN");
    case OBJ_STMT_YIELD:
        return snprintf(s, n, "OBJ_STMT_YIELD");
    case OBJ_STMT_FOR:
        return snprintf(s, n, "OBJ_STMT_FOR");
    case OBJ_STMT_CLASSDECLARATION:
        return snprintf(s, n, "OBJ_STMT_CLASSDECLARATION");
    case OBJ_EXPR_VALUE_LITERAL:
        return snprintf(s, n, "OBJ_EXPR_VALUE_LITERAL");
    case OBJ_EXPR_OPERATION:
        return snprintf(s, n, "OBJ_EXPR_OPERATION");
    case OBJ_EXPR_GROUPING:
        return snprintf(s, n, "OBJ_EXPR_GROUPING");
    case OBJ_EXPR_NAMEDVARIABLE:
        return snprintf(s, n, "OBJ_EXPR_NAMEDVARIABLE");
    case OBJ_EXPR_CALL:
        return snprintf(s, n, "OBJ_EXPR_CALL");
    case OBJ_EXPR_CALL_BUILTIN:
        return snprintf(s, n, "OBJ_EXPR_CALL_BUILTIN");
    case OBJ_EXPR_COLLECTION_INITIALIZER:
        return snprintf(s, n, "OBJ_EXPR_COLLECTION_INITIALIZER");
    case OBJ_EXPR_COLLECTION_ELEMENT:
        return snprintf(s, n, "OBJ_EXPR_COLLECTION_ELEMENT");
    case OBJ_EXPR_PAIR:
        return snprintf(s, n, "OBJ_EXPR_PAIR");
    case OBJ_EXPR_BUILTIN:
        return snprintf(s, n, "OBJ_EXPR_BUILTIN");
    case OBJ_EXPR_DOT:
        return snprintf(s, n, "OBJ_EXPR_DOT");
    case OBJ_EXPR_SUPER:
        return snprintf(s, n, "OBJ_EXPR_SUPER");
    case OBJ_EXPR_TYPE:
        return snprintf(s, n, "OBJ_EXPR_TYPE");
    case OBJ_EXPR_TYPE_STRUCT:
        return snprintf(s, n, "OBJ_EXPR_TYPE_STRUCT");
    case OBJ_EXPR_TYPE_INDEXED_COLLECTION:
        return snprintf(s, n, "OBJ_EXPR_TYPE_INDEXED_COLLECTION");
#endif
    default:
        return snprintf(s, n, "<implementation object %d>", o->type);
    }
    return 0;
}


ObjString* objectToString(const Obj* value) {
    char sb[INT_STRLEN_FOR_INT254];
    int l = snprintObj(sb, INT_STRLEN_FOR_INT254, value);
    return copyString(sb, l);
}
