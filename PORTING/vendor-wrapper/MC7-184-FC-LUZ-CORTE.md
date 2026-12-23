# FC 184 light across cuts, stutters in the log
Base 183. Not tested on a device.

- **183 on the device** (six photos of that run): the pitch is at 75, 81, 88 and 94 in four shots, so metering on the grass works. Two are wrong: 207 in one replay shot, taken two seconds after a dark one, and 152 where grass is a thin strip under white boards.
- **Defect, since 178**: the dim for high-contrast shots without grass never acted. A tile's rgb is already exposed, its log luminance is in the scene's own units (tile buffers in the 174 and 175 host logs: 0.26 against 6.0); the dim compared them as they were and always came out as 0. The test used one unit for both and passed. `mean.comp` now finds the exposure from the tiles and takes it out; the test reads each scene at two exposures.
- **Expected**: stands, close shots and sky settle up to 1.2 stops lower outdoors. The game's eye takes a second or two after a cut and starts from the shot before, which is the likely cause of the 207; it now starts nearer. That is an inference from the photos. The flash should be weaker, not gone.
- Menus and rooms (mean log luminance under 5; stands by day are at 6 and more) stay as metered.
- Grass counts from 1 % of the tiles, whole from 8 % (3 and 15 before). Before a dark stand the pitch is followed 85 % of the way.
- **Stutters**: 183's image cache made about a fifth fewer images in the match (3.2 a second against 4.0 in the 182 run, different matches) and no more frames (40 to 45 a second against 44). It stays on (`MC7_FC_KEEP=0` off). The process read 867,000 pages back from storage or zram in 313 s, about 8,000 a second at cuts; every build since 173 is in that range.
- **P105**: frames of 150 ms or more go to the display log with pages read back and images made, and every 1500 pictures the rate. `MC7_FC_LONG=0` off.
- **Other games**: everything changed since 172 is behind FC 27's title, by reading the diff. Sparking! ZERO's missing textures (reported with the 183 run) have no log yet; `MC7_DB_TEX114=1` gives it back the 114 decoder.
- Resolution, crowd, curve for whites, textures unchanged.
