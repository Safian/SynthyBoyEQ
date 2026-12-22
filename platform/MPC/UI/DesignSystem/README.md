# Design system

- [Token references](tokens.json): native style remains owned by upstream.
- [Token resolver](resolve_tokens.py): validates the pinned clean checkout and reads its public style API.
- [Visual and interaction policy](design.md)
- [Asset policy](assets.md)

`tools/generate-eq-skin.py` selects the pinned MpcKit Studio variant for the native skin and emits the same colour tokens into `StudioColors.h` for the GPU display.

No second native palette or copied geometry table is maintained. See [gallery](../ComponentGallery/README.md) for generation.
