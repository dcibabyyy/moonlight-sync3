# What this program is built from

Moonlight for SYNC 3 is GPL-3.0-or-later (see `LICENSE`). Versions are pinned in `tools/fetch.sh`.

| Part | Licence | How it is used |
|---|---|---|
| [moonlight-common-c](https://github.com/moonlight-stream/moonlight-common-c) with ENet and nanors | GPL-3.0, MIT | The streaming protocol, linked in |
| [moonlight-android](https://github.com/moonlight-stream/moonlight-android) | GPL-3.0 | Read to follow pairing and gamepad behaviour |
| [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 3.6.8 | Apache-2.0 or GPL-2.0-or-later | Encryption, linked in |
| [Opus](https://opus-codec.org) 1.5.2 | BSD-3-Clause | Sound decoding, linked in |
| [Expat](https://github.com/libexpat/libexpat) | MIT | Reading Sunshine's answers, linked in |
| TI XDAIS headers (`third_party/ti-xdais`) | BSD-3-Clause | Talking to the hardware video decoder |
| [SyncPlay](https://github.com/dcibabyyy/SyncPlay) | GPL-3.0 | Video decoder and NEON copy knowledge, and the test clip |

The drive's `LICENSES.txt` has the full text of each licence above.

QNX's and TI's libraries are not included: the program looks them up in the car while it runs. No Ford file and no part of
FMods' tools or of the Gamepad Support mod is included.

Moonlight and Sunshine are their authors' names. This is an independent port, not made by them.
