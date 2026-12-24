# 118.40.199-LIGHT-ID9

From 198. Host: Peanuts Native 0.2.2.1. Resolution: as chosen in the app. Not tested on a device.

The user, after one match at night and one by day in FC 27: a replay of the night match is lighter, and that is the level they want at night; by day some parts are still bright and others so dark that one cannot look at them. Snow, rain, shadows of the players: everything to be looked at.

Measured on both recordings (546 frames, 0 to 255):

- At night the pitch is at 52/86/46 in play and at 39/65/34 in the replays' wide camera; by day 65/87/31 in play and 47/62/20 from behind the goal. The driver could only hold a bright shot back, not bring a dark one up.
- By day a tenth of the picture is below 20 (the stand in the shade, the tunnel, black kits), in the first scenes 15 to 38 %; captures of the Switch 2 version mostly have less than a tenth. White was at 235, there 219 to 226.

- **P124**: a picture whose pitch is darker than in play is brought up to it (at most 1.3 of the level, white and black stay). Held from picture to picture: a trembling of 0.026 in the measurement shows as 0.0005. A picture that fades out does not get lighter.
- **P122**, new values: dark tones opened (13 -> 20, 26 -> 35, 51 -> 56), white at 224. Bright shots held at 115 % instead of 120. Still by the pixel alone.
- Simulated on both recordings: pitch (green) 92 to 94 at night in every camera (63 to 88 before), 88 to 96 by day (62 to 88 before); share of the picture below 20: 4.3 -> 2.1 % and 9.6 -> 6.6 %.
- Snow and rain: neither recording has them, and no public capture of the Switch 2 version with them was found. Rain has a pitch like the night's. Snow hides the pitch: P124 leaves it alone, only a picture that is too bright is held back.
- **P123** (wait for the window copy before the queue's lock) was slower on the device, twice: 25.5 ms beside 22.7, 39.9 beside 30.7. Off in FC 27 and no longer tried there, which takes away about a minute of slower turns in each first match. Sparking! ZERO still tries it.

Switches: `MC7_FC_RAISE` (percent of play's light a dark pitch is brought up to, 40 to 150, 108 unless set, 0 off), `MC7_FC_LOOK`, `MC7_FC_EVEN` (now 115).
