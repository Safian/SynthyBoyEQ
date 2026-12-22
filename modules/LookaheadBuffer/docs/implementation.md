# LookaheadBuffer — baseline implementation

Capacity fixed at construction, allocation outside process. Caller handles finite samples and changing latency while stopped.

[Public API / source](../include/LookaheadBuffer/LookaheadBuffer.h) · [Test source](../tests/test.cpp). This is a scalar host baseline, not a production optimization decision. No MPC validation yet.
