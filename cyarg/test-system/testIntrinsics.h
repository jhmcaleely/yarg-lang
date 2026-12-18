//
//  testIntrinsics.h
//  yarg
//
//  Created by dlm on 25/11/2025.
//

#include <stdbool.h>
#include <stdint.h>

typedef struct Value Value;

void testIntrinsicsSync(Value *);
void testIntrinsicsExpectRead(size_t address, uint32_t value);
void testIntrinsicsExpectReadAnyValue(size_t address);
void testIntrinsicsExpectWrite(size_t address, uint32_t value);
void testIntrinsicsExpectWriteAnyValue(size_t address);
void testIntrinsicsSetMemory(size_t address, uint32_t value);
bool testIntrinsicsTriggerInterrupt(uint32_t intId, bool immediately);
bool testIntrinsicsTriggerInterruptNamed(char const *, bool immediately);
