# DynamicsGainComputer parameter contract

The [control definitions](../parameters.json) supply threshold, ratio and knee limits and the available modes. The caller supplies detector level and signed range in dB. Validation of the UI bounds belongs to the caller. The stateless kernel rejects nonfinite inputs, a ratio below unity and a negative knee.
