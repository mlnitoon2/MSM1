# Pass 5 — AE decoding and resource loaders

**Superseded:** Pass 6 confirms that the provisional format is the rev drive's Rev 1. See [PASS6.md](PASS6.md) for the corrected frame layout and validation.

HydraLegacy MSM2012 format added from ARMv7 reader functions:
AEAnim::read 0x228398, xml_AEComp::read 0x2282b4,
xml_AEObj::read 0x2281b4, xml_AEFrame::read 0x228140.
Each early frame has 104 bytes of time and channel data, four sprite-flag
bytes, a padded string, 12 trailing bytes, and another padded string.
An independent Python probe of the original IPA consumed 110 distinct
animation files to EOF. The C++ regression test requires the same count.

Native LoaderAEAnim and LoaderSpriteSheet constructor names occur at
0x158e34 and 0x158d20. Portable resource loaders use the existing Hydra
cache, the early fixed-frame format, and TexturePacker atlas decoding.
Startup now parses stickers.bin and loads hud01.xml rather than caching
opaque bytes. Tests cover composition names/dimensions, cache identity,
atlas cell existence and sticker draw submission. The original loader
class layout, late frame field semantics, exact pose fidelity and original
menu interaction still need investigation. The Android view is not yet
an original Menu Redux rendering.
