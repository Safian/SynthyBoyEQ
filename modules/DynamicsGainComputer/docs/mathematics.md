# DynamicsGainComputer — baseline mathematics

Let x be level minus threshold for compression, reversed for downward expansion. Soft-knee positive-part is zero below −K/2, (x+K/2)^2/(2K) within knee, x above K/2. Reduction is capped after multiplication by 1−1/R (compression) or R−1 (expansion).

Signed EQ range R maps the nonnegative capped reduction magnitude D to sgn(R)D, with cap |R|. Activation law and correction sign are independent.
