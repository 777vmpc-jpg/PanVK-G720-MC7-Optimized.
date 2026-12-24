# 118.40.198-LIGHT-ID9

From 197. Host: Peanuts Native 0.2.2.1. Resolution: as chosen in the app. Not tested on a device.

The user: "the character is very white, the lighting, the crowd, everything", with two recordings of the game's Switch 2 version, and a link to malisx2.

- The user's copy is the version for the first Switch (host log: NVN1). Its own light is bright: public captures of it have the pitch at 85/110/54 to 116/146/82, the user's recording of 195 98/119/43. The Switch 2 version is darker: 47/61/13 to 67/105/43 in public captures, half of the picture below 30 to 80 of 255 (ours: 80 to 120), white shirts at 219 to 226 (ours: 255).
- **P122**: the match, replays and scenes get that light in the host's last draw: middle tones a quarter lower, black as the game has it, white at 235, a little less red in the grass. By the pixel alone, after the level of 197. On the recording: pitch 107/130/47 -> 70/92/35. It replaces the lighter dark tones of 196 there; menus as in 197.
- **P120** (Sparking! ZERO): the host cuts one pass into about 15 pieces a frame in fights; on this GPU each piece writes its targets to memory and reads them back. Pieces of the same pass are joined where nothing in between needs the memory, with a full barrier where something does. Same pixels as before in every test; synchronization validation without messages.
- **P123** (both games): Android's queueBuffer waits for the window copy before while the host holds its queue's lock (FC 27 9.7 ms a frame, Sparking! ZERO 4.5 to 5), and the next frame cannot be submitted. The same wait is made before the lock, tried in the first match or fight in turns of 10 s, kept if a frame takes 2 % less.
- **P121**: the GPU's own clock around every command buffer, for the blocks of 80 to 220 ms in fights whose cause no log says.
- malisx2 0.8.0 (looked through from 0.7.2 on): a whole driver of its own, not on Arm's. Nothing in it about this game's light; its own fixes (AFBC tiles, CRC table, point size) are for its own code. What applied here is in since P93.

Switches: `MC7_FC_LOOK` (0 to 100, 100 unless set, 0 the light of 197), `MC7_MERGE=0`, `MC7_PRESENT_EARLY` (0 never, 1 always), `MC7_GPU_CLOCK=0`.
