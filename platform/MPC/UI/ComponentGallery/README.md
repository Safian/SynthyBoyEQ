# Component Gallery

Development-only fragment generator; see [native-first policy](../native-first.md) and [design system](../DesignSystem/README.md).

The [generator](native_gallery.py) checks representative bindings across the five pages. [Native factories](native_factories.py) compose existing upstream dial, selector, action, toggle, segmented group, label, focus, meter and panel APIs. Definitions are unbound: no host IDs, Q-Link mappings, numeric menus or loadable skin are claimed. Asset output is staged in a temporary directory to prevent partial publication on generation failure.

```sh
python3 platform/MPC/UI/ComponentGallery/native_gallery.py --plan-only
python3 -m unittest discover -s platform/MPC/UI/ComponentGallery -p 'test_*.py'
python3 platform/MPC/UI/ComponentGallery/native_gallery.py --upstream /path/to/SynthyBoy --output /tmp/eq-native-gallery --allow-upstream-reuse
```

Actual generation requires a clean checkout of the [reviewed revision](../Compatibility/upstream.json), upstream dependencies and explicit reuse approval. No upstream source or assets are bundled. Actual generation and hardware verification remain pending.
