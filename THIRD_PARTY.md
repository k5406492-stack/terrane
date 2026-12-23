# Parts by others

Everything in this repository is Terrane's own (see [LICENSE](LICENSE)), except the licence text in
`licenses/`. The ready-made `terrane.tns` also contains these, unchanged:

| Part | From | Licence |
|---|---|---|
| `libndls`, `libsyscalls`, the start-up code and the program loader | the [Ndless](https://github.com/ndless-nspire/Ndless) SDK, commit `37d61aa`, where their source is | mostly the [Mozilla Public License 1.1](https://github.com/ndless-nspire/Ndless/blob/master/Mozilla-Public-License-v1.1.html); some files have their own notice |
| The C library | [newlib](https://sourceware.org/newlib/) 4.5.0 | BSD-style, full text in [licenses/COPYING.NEWLIB.txt](licenses/COPYING.NEWLIB.txt) |
| `libgcc` | [GCC](https://gcc.gnu.org/) 14.2 | GPL 3 with the [GCC Runtime Library Exception](https://www.gnu.org/licenses/gcc-exception-3.1.html) |

Ndless itself is not included: you need it on the calculator to run the game.
