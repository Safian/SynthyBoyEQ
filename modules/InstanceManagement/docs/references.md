# Registry references

The [public API](../include/InstanceManagement/InstanceManagement.h) defines lifetime and sequence semantics. ISO C++17 mutex synchronization and join completion are the relevant library contracts, see [mutex requirements](https://eel.is/c++draft/thread.mutex.requirements) and [thread members](https://eel.is/c++draft/thread.thread.member). Only the standard library and platform threads are required.
