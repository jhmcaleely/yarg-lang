#include "ast.h"

#include <stdlib.h>
#include <stdio.h>
#include <inttypes.h>
#include <assert.h>

#include "memory.h"
#include "object.h"
#include "object_gc.h"
#include "big-int/big-int.h"
#include "yargobject.h"
#include "routine.h"

#include "debug.h"

ObjAst* newObjAst() {
    ObjAst* ast = ALLOCATE_OBJ(ObjAst, OBJ_AST);
    return ast;
}

ObjStmt* pushNewStmt(ObjRoutine* context, ObjType type, int line) {
    ObjStmt* stmt = NULL;
    switch (type) {
        case OBJ_STMT_EXPRESSION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_EXPRESSION); break;
        case OBJ_STMT_RETURN: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_RETURN); break;
        case OBJ_STMT_YIELD: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_YIELD); break;
        case OBJ_STMT_PRINT: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_PRINT); break;
        case OBJ_STMT_ERROR: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtExpression, OBJ_STMT_ERROR); break;
        case OBJ_STMT_BLOCK: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtBlock, OBJ_STMT_BLOCK); break;
        case OBJ_STMT_IF: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtIf, OBJ_STMT_IF); break;
        case OBJ_STMT_WHILE: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtWhile, OBJ_STMT_WHILE); break;
        case OBJ_STMT_FOR: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFor, OBJ_STMT_FOR); break;
        case OBJ_STMT_POKE: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtPoke, OBJ_STMT_POKE); break;
        case OBJ_STMT_PLACEDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtPlaceDeclaration, OBJ_STMT_PLACEDECLARATION); break;
        case OBJ_STMT_VARDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtVarDeclaration, OBJ_STMT_VARDECLARATION); break;
        case OBJ_STMT_FUNDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFunDeclaration, OBJ_STMT_FUNDECLARATION); break;
        case OBJ_STMT_CLASSDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtClassDeclaration, OBJ_STMT_CLASSDECLARATION); break;
        case OBJ_STMT_FIELDDECLARATION: stmt = (ObjStmt*) ALLOCATE_OBJ(ObjStmtFieldDeclaration, OBJ_STMT_FIELDDECLARATION); break;
        default: assert(!"Unsupported statement type in pushNewStmt"); break;
    }
    push(context, IMPL_OBJ_VAL(stmt));
    stmt->line = line;
    return stmt;
}

ObjStmt* pushNewStmtDeclaration(ObjRoutine* context, ObjType type, const char* name, int nameLength, int line) {
    ObjStmt* stmt = pushNewStmt(context, type, line);

    ObjString* objName = copyString(name, nameLength);
    switch (type) {
        case OBJ_STMT_VARDECLARATION: ((ObjStmtVarDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_FUNDECLARATION: ((ObjStmtFunDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_CLASSDECLARATION: ((ObjStmtClassDeclaration*)stmt)->name = objName; break;
        case OBJ_STMT_FIELDDECLARATION: ((ObjStmtFieldDeclaration*)stmt)->name = objName; break;
        default: assert(!"Unsupported statement type in pushNewStmtDeclaration"); break;
    }
    return stmt;
}

void appendPlaceAlias(ObjRoutine* context, ObjStmtPlaceDeclaration* place, ObjExpr* location, const char* name, int nameLength) {
    ObjPlaceAlias* alias = ALLOCATE_OBJ(ObjPlaceAlias, OBJ_PLACEALIAS);
    push(context, IMPL_OBJ_VAL(alias));
    alias->name = copyString(name, nameLength);
    alias->location = location;
    appendToDynamicObjArray(&place->aliases, (Obj*)alias);
    pop(context);
}

bool isNilExpr(ObjExpr* expr) {
    if (expr->obj.type == OBJ_EXPR_VALUE_LITERAL) {
        ObjExprValueLiteral* lit = (ObjExprValueLiteral*)expr;
        return IS_NIL(lit->value);
    } else {
        return false;
    }
}

ObjExprOperation* newExprOperation(ObjExpr* rhs, ExprOp op) {
    ObjExprOperation* operation = ALLOCATE_OBJ(ObjExprOperation, OBJ_EXPR_OPERATION);
    operation->rhs = rhs;
    operation->operation = op;

    return operation;
}

ObjExprGrouping* newExprGrouping(ObjExpr* expression) {
    ObjExprGrouping* grp = ALLOCATE_OBJ(ObjExprGrouping, OBJ_EXPR_GROUPING);
    grp->expr.nextExpr = NULL;
    grp->expression = expression;
    return grp;
}

ObjExprNamedVariable* newExprNamedVariable(ObjRoutine* context, const char* name, int nameLength) {
    ObjExprNamedVariable* var = ALLOCATE_OBJ(ObjExprNamedVariable, OBJ_EXPR_NAMEDVARIABLE);
    push(context, IMPL_OBJ_VAL(var));
    var->name = copyString(name, nameLength);
    pop(context);
    return var;
}

ObjExprValueLiteral* newExprValueLiteral(Value value) {
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    lit->value = value;
    return lit;
}

ObjExpr* newExprValueNil() {
    return (ObjExpr*) newExprValueLiteral(NIL_VAL);
}

ObjExprValueLiteral* newExprStringLiteral(ObjRoutine* context, const char* str, int strLength) {
    ObjExprValueLiteral* string = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(context, IMPL_OBJ_VAL(string));
    string->value = STRING_VAL(copyStringWithEscapes(str, strLength));
    pop(context);
    return string;
}

ObjExprValueLiteral* newExprNumberFromCint(ObjRoutine* context, int constant) {
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(context, IMPL_OBJ_VAL(lit));
    allocateIntValue(&lit->value, DECIMAL_DIGITS_BOUND(int));
    int_set_i(constant, AS_INT(lit->value));
    AS_BIG_SMALL_INT(lit->value).literal_ = true;
    AS_INT(lit->value)->literal_ = true;
    pop(context);
    return lit;
}

ObjExprValueLiteral* newExprNumberFromCstring(ObjRoutine* context, const char* str, int strLength) {
    ObjExprValueLiteral* val = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    int il = INT_DIGITS_FOR_S(strLength);
    push(context, IMPL_OBJ_VAL((Obj*)val));

    allocateIntValue(&val->value, il);
    int_set_s(str, AS_INT(val->value));
    AS_BIG_SMALL_INT(val->value).literal_ = true;
    AS_INT(val->value)->literal_ = true;

    pop(context);
    return val;
}

ObjExprValueLiteral* newExprNumberFromCuint64(ObjRoutine* context, uint64_t number) {
    ObjExprValueLiteral* lit = ALLOCATE_OBJ(ObjExprValueLiteral, OBJ_EXPR_VALUE_LITERAL);
    push(context, IMPL_OBJ_VAL(lit));
    allocateIntValueFromCuint64(&lit->value, number);
    AS_BIG_SMALL_INT(lit->value).literal_ = true;
    AS_INT(lit->value)->literal_ = true;
    pop(context);
    return lit;
}


ObjExprCall* newExprCall() {
    ObjExprCall* call = ALLOCATE_OBJ(ObjExprCall, OBJ_EXPR_CALL);
    return call;
}

ObjExprCallBuiltin* newExprCallBuiltin(ObjExprBuiltin* callee) {
    ObjExprCallBuiltin* call = ALLOCATE_OBJ(ObjExprCallBuiltin, OBJ_EXPR_CALL_BUILTIN);
    call->callee = callee;
    callee->calledImmediately = true;
    return call;
}

ObjExprCollectionInitializer* newExprCollectionInitializer() {
    ObjExprCollectionInitializer* collection = ALLOCATE_OBJ(ObjExprCollectionInitializer, OBJ_EXPR_COLLECTION_INITIALIZER);
    return collection;
}

ObjExprCollectionElement* newExprCollectionElement() {
    ObjExprCollectionElement* collection = ALLOCATE_OBJ(ObjExprCollectionElement, OBJ_EXPR_COLLECTION_ELEMENT);
    return collection;
}

ObjExprTypeIndexedCollection* newExprTypeIndexedCollection() {
    ObjExprTypeIndexedCollection* collection = ALLOCATE_OBJ(ObjExprTypeIndexedCollection, OBJ_EXPR_TYPE_INDEXED_COLLECTION);
    return collection;
}

ObjExprPair* newExprPair(ObjExpr* a, ObjExpr* b) {
    ObjExprPair* pair = ALLOCATE_OBJ(ObjExprPair, OBJ_EXPR_PAIR);
    pair->a = a;
    pair->b = b;
    return pair;
}

ObjExprBuiltin* newExprBuiltin(ExprBuiltin fn, int arity) {
    ObjExprBuiltin* builtin = ALLOCATE_OBJ(ObjExprBuiltin, OBJ_EXPR_BUILTIN);
    builtin->expr.nextExpr = NULL;
    builtin->builtin = fn;
    builtin->arity = arity;
    return builtin;
}

ObjExprDot* newExprDot(ObjRoutine* context, const char* name, int nameLength) {
    ObjExprDot* expr = ALLOCATE_OBJ(ObjExprDot, OBJ_EXPR_DOT);
    push(context, IMPL_OBJ_VAL(expr));
    expr->name = copyString(name, nameLength);
    pop(context);
    return expr;
}

ObjExprSuper* newExprSuper(ObjRoutine* context, const char* name, int nameLength) {
    ObjExprSuper* expr = ALLOCATE_OBJ(ObjExprSuper, OBJ_EXPR_SUPER);
    push(context, IMPL_OBJ_VAL(expr));
    expr->name = copyString(name, nameLength);
    pop(context);
    return expr;
}

ObjExprTypeLiteral* newExprType(ExprTypeLiteral type) {
    ObjExprTypeLiteral* expr = ALLOCATE_OBJ(ObjExprTypeLiteral, OBJ_EXPR_TYPE);
    expr->type = type;
    return expr;
}

ObjExprTypeStruct* newExprTypeStruct() {
    ObjExprTypeStruct* expr = ALLOCATE_OBJ(ObjExprTypeStruct, OBJ_EXPR_TYPE_STRUCT);
    return expr;
}

ObjString* valueAsSourceString(Value value) {
    if (IS_STRING(value)) {
        ObjString* str = AS_STRING(value);
        char* sourceStr = ALLOCATE(char, str->length + 3); // for quotes and null terminator
        snprintf(sourceStr, str->length + 3, "\"%s\"", str->chars);
        return takeString(sourceStr, str->length + 2);
    } else {
        ObjString* str = valueToString(value);
        return str;
    }
}
