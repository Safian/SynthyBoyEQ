# Reference contracts

Decimal roundtrip uses the C++ standard [numeric limits](https://eel.is/c++draft/numeric.limits.members) definition of max_digits10. The [band field registry](../../../plugin/ParameterRegistry/README.md) defines physical and normalized units. The [full-state codec](../../../plugin/PluginState/docs/feature.md) owns the enclosing schema. [Golden records](../tests/test.cpp) specify expected decimal text independently of the encoder.
