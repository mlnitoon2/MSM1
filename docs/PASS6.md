# Pass 6 — Rev drive alignment

Reference: rev drive supplied by the project owner. README chart lists
Rev 0 (Hamster Cannon), Rev 1 (MSM 1.0.0, Buster Bash), Rev 1.5 (Raft
Pirates), Rev 2 (MSM 1.0.5, MMS Beta, Greatfruit Grove, MSM Vita),
Rev 2.5 (My Muppet Show), Rev 2.75 (Finders Keep), Rev 3 (MSM 1.3.0,
Monster Choir), Rev 4 (MSM 1.3.3, MSM Composer), Rev 4.5 (Demo MSM,
MSM Teachers Guide), Rev 5 (MSM 3.0.3), Rev 6 (MSM 4.5.0).
Credits: sethmsm; Rev 1 parser based on iestyn129's work. The provided
license is BSD Zero Clause for the listed scripts.

The supplied rev1-2-json.py and binfile.py were executed against all
110 identified AE files of the 1.0.2 IPA, with full EOF consumption.
Results: 406 compositions and 75,965 frames. All frames have unk1
immediate -1, x/y 0, and unk2 immediate 1, value 0. The second field was
previously misidentified as a string. HydraLegacy now uses Rev1 only.

| File | Composition | Size | Layers | Frames | Duration | loop_offset |
| --- | --- | --- | --- | --- | --- | --- |
| island01.bin | island01_loop01 | 3744x1872 | 45 | 1042 | 40s | 0 |
| island02.bin | Comp 1 | 3744x1872 | 28 | 307 | 40s | 0 |
| island03.bin | Comp 1 | 3744x1872 | 43 | 434 | 40s | -1 |

IslandAnimation is a portable native holder that loads these exact
compositions, submits them to Hydra's renderer and respects their
loop offsets. It is not yet wired into the login flow or an island
gameplay state. The render accuracy of individual layers remains
unverified. Native C++ tests check the reference inventory, the
source id/index distinction and island timing.

The Android workflow now requests platform-tools rather than the
obsolete tools package from setup-android. No new original game
assets or third-party scripts were copied to the public repository.
