# Interaction choices

Compare bounded insertion order with an independently sorted list of (frequency, slot) pairs. The two orders match through forward and reverse wraps. Retain the fixed-size implementation because it needs no dynamically allocated container. Persistent IDs follow moves, whereas generations invalidate references to replaced slot occupants. Copying the next-ID counter with the candidate bank prevents rejected imports from exhausting the allocator. See [measurements](benchmarks.md).
