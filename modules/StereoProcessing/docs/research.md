# Routing decision

The [M/S convention](references.md) yields projectors P for the five placements. A separate pair of L/R recurrences on P times the input gives a reference for the selected signal. Adding the untouched complement gives the full routed output. This detects gain, polarity, state and crossfeed errors without invoking the production encoder in the reference.

Retain scalar projection and one active filter for mono routes. The separate reference performs two recurrences even for a rank-one projection. Both agreed within the [test limits](verification.md). No claim of optimal throughput follows from that comparison.
