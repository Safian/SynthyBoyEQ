# Registry choices

All slot accesses and ID assignment occur under the same mutex. A successful close clears the record before unlocking. Subsequent opens cannot assign a previously used identifier because the counter rejects exhaustion. Publish rechecks the ID and sequence inside the critical section. Snapshot owns all returned strings and vectors. A reference into a reusable slot would lose these lifetime guarantees.

The caller must join all users before destroying the registry. A snapshot can outlive its registration. Mutex waits and copying disqualify this design for audio callbacks. The local protocol supplies no host discovery, cross-process synchronization or clock alignment. See [measurements](benchmarks.md).
