# 118.40.203: less GPU work a frame

Base: 118.40.202. Host: Peanuts Native 0.2.2.1. Resolution, light and frame limit are untouched.

There is no 30 fps limit in scenes and replays: the host's limit is 60, the game's own regulator is held at 60, and every picture is shown at the first refresh it is
ready for. In the 202 run the GPU needed 29 to 35 ms for such a frame and 17 to 19 ms for one of play.

| Part | Game | What changes | Off |
|---|---|---|---|
| P130 | FC 27 | The crowd's 12 MiB go to the GPU's images in every frame that shows it; now only the rows the GPU changed since the last time, all of them every 250 ms | `MC7_FC_ROWS=0` |
| P131 | Sparking! ZERO | The temporal filter (3.3 ms a frame) reads its neighbours from the textures; two copies in shared memory and three of four barriers are gone | `MC7_DB_GATHER=0` |
| P132 | both | Anisotropic filtering held at 4 places a read; what the game asks for is counted | `MC7_ANISO=0` |

Checked: P131 against the game's own module on a software device, 24 rounds of random pictures, no bit different; P130 over the real mirror, the image equal to the
storage after every upload and every pass, 781 of 6400 rows sent. The time saved has not been measured on a device.

Log lines to read: `P130 crowd uploads`, `P131 DB temporal filter`, `P132 samplers`.
