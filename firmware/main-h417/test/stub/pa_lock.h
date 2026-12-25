/* test/stub - one thread: nothing to lock */
#pragma once
struct IrqLock {
    ~IrqLock() {}
};
