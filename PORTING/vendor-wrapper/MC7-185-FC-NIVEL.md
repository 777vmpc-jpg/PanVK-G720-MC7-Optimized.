# FC 185 every camera at play's light, weaker whites
Base 184. Not tested on a device.

- **184 on the device** (five photos, two videos): grass luma 103 to 109 of 255 in play, 149 in the broadcast view, 161 to 167 at a corner, about 154 in a close shot. The video holds 149 for half a second and then cross-fades to 114: those cameras settle brighter, it is not the eye adapting. No metering (P97) reaches that.
- **P106**: the host's last draw is one covering triangle. Its vertex shader measures the finished picture at 576 points: the grass where there is any, else the whole picture. Its pixel shader lowers a picture brighter than play in the same frame. It never brightens, stops at 0.6, and lowers white less than the middle, so scores and text lose little.
- **Whites**: they end at 75 % of the screen (191 of 255) instead of 82 % (209); held from 58 % on instead of 70 %. In a lowered picture they end lower still.
- **Menus** go to the screen as they were (depth of the viewport, as in 182). Resolution and crowd are unchanged.
- **Checked here**: with the host's own shaders on a software Vulkan device, against the same sum in C: five pictures, SGSR 1 and the turned copy, no wrong pixel. Replayed over the user's photos: corner 161 to 98, broadcast 149 to 102, play 103 to 100. Over the two videos (2711 pictures) the level moves 0.0005 or less between typical pictures of one shot, 0.028 at the 99th percentile. That replay is a Python copy of the formula on compressed pictures.
- **Cost**: 576 texture reads for each of three vertices, once a picture. Not measured on the device.
- **Keys**: `MC7_FC_LEVEL=<60..160>` (percent of play's light, 0 off), `MC7_FC_HILIGHT=<50..99>` (64 is 184's).
- **Log**: `P106 the finished picture is measured`, and `level on (P106)` in the `P103 host's last step` line. `level off` there means that the host's vertex shader was not recognised.
- **Sparking! ZERO**: the display log of 184 (25 s, 23 Dec 11:52) has no texture error: ASTC checks with 0 mismatches, 13,177 BC and 1,212 ASTC uploads, 0 rejected, 0 errors. Nothing is changed for it. The user says an earlier build they sent shows them right; the one on record is 172. By reading the diff, 172 and 184 run the same code for this title (the parts not behind FC 27's title depend on P69, which its log does not show). Cause unknown; to settle: 172 against 185 in the same scene, with a photo. `MC7_DB_TEX114=1` gives the 114 decoder.
- **Stutters** at loading, kick-off and cuts are not addressed: the frames of up to 2.4 s in 184's logs hold about 74 ms of image creation in the driver.
