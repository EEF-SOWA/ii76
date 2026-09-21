# eon_dsp vendored copy — provenance

This directory is a **verbatim snapshot** of the EON first-party shared DSP core,
vendored so the EE-1176 plugin does not build against a live reference checkout.

| Field | Value |
|---|---|
| Source repo | `/Users/sungha/Desktop/EON LLM wiki/EON Audio Plugin/eon_dsp` |
| Source commit | `c8e71f3c826e43f574804ecf63edaea1f34120ad` ("test: harden eon dsp core contracts") |
| Copy date | 2026-09-22 |
| Copied files | `Dsp/*.h` (11 headers), byte-identical to the source |
| Method | `cp eon_dsp/Dsp/*.h third_party/eon_dsp/Dsp/` — no edits |

## External dependencies

`Dsp/*.h` include only standard library headers plus each other. `<immintrin.h>` in
`RtGuard.h` is guarded by `__SSE__`. The upstream repo's `third_party/` (simde, sst-*)
is **not** referenced by any header here and is not vendored.

## License

The source repository has **no LICENSE file**. All commits are from the same account,
so this is treated as first-party EON code, but the license must be stated explicitly
before any public distribution.

## Integrity

SHA-256 of the vendored headers:

```
2aac9bc95f613e72f65e43e7dcb47363cd210c39cef245fc8df605950e1f0f44  Dsp/Adaa.h
d7e6e507e89a423e62f89872bb9a287e323a9fe8fb13b331ea846bd946c545b4  Dsp/Measure.h
6c314580c2fc10beb84b01bf8d751093b050b66d3097aa9fd413add8ce8fcd74  Dsp/Oversampling.h
33feb482fc6ba5a85a10b88328441b1eefcd24a61f739c13943c1b5b671c26b1  Dsp/Rng.h
71447285e085d983bf01a683dc88e93787034c9517cec3217087bebd554b96b8  Dsp/RtGuard.h
d37a1341d79566155e68bced2158d8f41316328a4a794c51f66a592ec98cddc4  Dsp/Solvers.h
b7f38e092173584fcf926a2b79a2db2efe8b87d414d1a6040f644051e9eb49bd  Dsp/Stages.h
bc8612dbf386d104cb41339aa83200b31fd42c8f4d5c3a5649e04f9cb7f05d7f  Dsp/Transformer.h
2fc0f9518ebebd9e2c7b538899a52a085d689ad9cd6b476386bb690e006a8b7a  Dsp/Triode.h
122e32eb4630165b13571f553af11e3036bb3b406d9404bc380f2cb3b5735ebb  Dsp/Wdf.h
fd92e4814432828622a8d21077495150cde2a15cf509621d9093704146aa3c78  Dsp/Zdf.h
```

## Updating

Re-copy from the canonical checkout, update `REVISION` and this file in the same commit,
then run `dsp-tests/run-all.sh` and the plugin build before adopting the new revision.

