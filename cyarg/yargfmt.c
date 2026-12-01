#include "common.h"
#include "scanner.h"
#include "ast.h"
#include "parser.h"
#include "value_cell.h"
#include "vm_mutex.h"
#include "memory.h"
#include "heap.h"
#include "object_gc.h"
#include "yargobject.h"
#include "object_gc_impl.h"
#include "stringstore.h"

#include <stdlib.h>
#include <stdarg.h>
#include <sysexits.h>
#include <string.h>
#include <assert.h>

typedef struct ValueNode {
    struct ValueNode* next;
    Value val;
} ValueNode;

typedef struct ObjRoutine {
    ValueNode* stack;
} ObjRoutine;

ObjRoutine global_context;
vm_mutex  placeholder;

void fatalVMError(const char* format, ...) {
    va_list args;
    va_start(args, format);
    vfprintf(stderr, format, args);
    va_end(args);

    PRINTERR("fatal VM error\n");
    exit(5);
}

void init_context(ObjRoutine* routine) {
    memset(routine, 0, sizeof(ObjRoutine));
    routine->stack = NULL;
}

void end_context(ObjRoutine* routine) {
    assert(routine->stack == NULL);
}

void markRoutine(ObjRoutine* routine) {
    ValueNode* cursor = routine->stack;
    while (cursor) {
        markValue(cursor->val);
        cursor = cursor->next;
    }
}

void push(ObjRoutine* routine, Value value) {
    ValueNode* node = heap_allocate(sizeof(ValueNode));
    if (node) {
        node->next = routine->stack;
        node->val = value;
        routine->stack = node;
    }
}

Value pop(ObjRoutine* routine) {
    assert(routine->stack);
    ValueNode* head = routine->stack;
    Value ret = head->val;
    routine->stack = head->next;
    heap_free(head);
    return ret;
}

void popN(ObjRoutine* routine, size_t count) {
    for (size_t index = 0; index < count; index++) {
        pop(routine);
    }
}

Value peek(ObjRoutine* routine, int distance) {
    assert(routine->stack);
    ValueNode* cursor = routine->stack;
    for (size_t index = 0; index < distance; index++) {
        cursor = cursor->next;
    }
    return cursor->val;
}

void init_memory(void) {

    memset(&stringStore, 0, sizeof(StringStore));
    memset(&placeholder, 0, sizeof(vm_mutex));

    vm_mutex_init(&placeholder);
    vm_heap_init(&placeholder);

    vm_objects_init(&placeholder);
}

void end_memory(void) {
    vm_objects_free();
}

void markVMRoots(void) {
    markRoutine(&global_context);
}

void usageMessage(FILE* destination) {
    fputs("Usage:\n"
          "\tyargfmt\n"
         , destination);
}

const char* getArgument(int argc, const char* argv[], const char* name) {
    for (int i = 1; i < argc - 1; i++) {
        if (strcmp(argv[i], name) == 0) {
            return argv[i + 1];
        }
    }
    return NULL;
}

void pushFileAsString(ObjRoutine* context, FILE* file) {
    int size = fseek(file, 0, SEEK_END);
    size = ftell(file);
    char* buffer = vm_allocate(size + 1);
    rewind(file);
    fread(buffer, 1, size, file);
    buffer[size] = '\0';
    ObjString* source = takeString(buffer, size);
    push(context, STRING_VAL(source));
}

int formatSource(ObjRoutine* context, FILE* input) {

    pushFileAsString(context, input);

    Value source = peek(context, 0);

    ObjScanner* scanner = newScanner(AS_STRING(source));
    push(context, IMPL_OBJ_VAL((Obj*)scanner));

    ObjAst* ast = newObjAst();
    push(context, IMPL_OBJ_VAL((Obj*)ast));

    ObjParser* parser = newParser(context, ast, scanner);
    push(context, IMPL_OBJ_VAL((Obj*)parser));

    Value parseErrors = parse(context);
    push(context, parseErrors);
    if (IS_NIL(parseErrors)) {
        printStmts(ast->statements);
    }

    popN(context, 5);
    return 0;
}

int main(int argc, const char* argv[]) {
    if (argv[1] && strcmp(argv[1], "--help") == 0 && argc == 2) {
        usageMessage(stdout);
        return EX_OK;
    }

    init_memory();
    init_context(&global_context);
    
    int returnCode = EX_OK;
    FILE* input = stdin;
    if (argv[1]) {
        input = fopen(argv[1], "r");
        if (input == NULL) {
            perror("Failed to open input file");
            return EX_NOINPUT;
        }
    }

    returnCode = formatSource(&global_context, input);
    if (input != stdin) {
        fclose(input);
    }

    end_context(&global_context);
    end_memory();

    return returnCode;
}

