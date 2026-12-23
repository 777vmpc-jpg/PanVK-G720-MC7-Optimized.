# Sparking! ZERO: missing textures (187)
Base 186. FC 27 unchanged. Not tested on a device.

- **Compared**: the user's 163 run that was fine (`MC7-163-FC158`, commit `c7ebce4` of `mali/mc7-151-cp31-id9`) and the 184 run with textures missing; same phone, host b208 and game.
- **Cause (P107)**: the game keeps BC7 textures as linear and reads them as sRGB too. The driver holds them as RGBA8. Commit `4eb83cd` (154) made the sRGB view; the line 167 to 186 started from 148 and never had it, so `bc_create_view` refused that view with `VK_ERROR_FORMAT_NOT_SUPPORTED` and wrote nothing to the log. The 163 log shows the view asked for and made (`BC twin view=146 native=43 result=0`).
- **Fix**: the 154 change as it was, with its tests, one of them on lavapipe. The log now says `P107 BC7 twin ... result=0`.
- **Also as in 163, this game only**: `DM_VK_CHUNK=256`, `DM_VK_ENC_BATCH=4096`, `MC7_TRUNC_OPT=0` (some P94 variants fail validation there), the launcher's picture shape instead of a forced 20:9 (`MC7_AUTO_20_9=1` widens it), and none of the fork's `DM_VK_MALI_*` switches, which the b208 source does not read.
- **Not taken from 163**: its pool reuse for push descriptors, reset outside the lock and the per-title generic defaults.
