# Dither research

[R. A. Wannamaker, The Theory of Dithered Quantization, University of Waterloo (1997)](https://uwspace.uwaterloo.ca/items/3e8336cc-a6ea-43c9-bdbc-7256bfdbcca8) and [Wannamaker et al., A Theory of Non-Subtractive Dither](https://www.robertwannamaker.com/writings/ieee.pdf) motivate triangular dither for constant first and second error moments. Retain the two-draw approach over one uniform draw, which would leave exact digital zero silent under rounding. This stage targets explicit fixed-point output. Leave it disabled for unquantized output.

The sources inform the analysis. No external implementation or assets were imported. See the [verification](verification.md) and [native measurements](benchmarks.md).
