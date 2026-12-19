# Measured programs

The C the ExtenSilica server measures. `xs_ref` is the software and `xs_acc` uses the
extension. Both write the same bytes, and the server compares them.

| File | Software side |
| --- | --- |
| `xs_user.c` | only the last phasors are used: folded DFTs of the last cycle |
| `xs_second.c` | every phasor up to date at every sample, as a relay needs |

`manifest` describes the core of each side and `gen_input.py` writes the input. `xs.h`
comes from the server; on any other system, declare the two functions yourself.
