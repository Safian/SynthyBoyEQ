# LookaheadBuffer parameter contract

The [empty control map](../parameters.json) is intentional. The constructor takes an integer delay in samples. Only the owner may change latency by preparing a replacement before processing. Reset clears history and retains capacity.
