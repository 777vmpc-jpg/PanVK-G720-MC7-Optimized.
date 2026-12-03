# P35 logging reconstruction
Inspired by publicly documented Faux123 startup display report, not private source. https://github.com/faux123/panvk-faux123-driver-ace/releases

- Direct Download file mc7_display_<process>_<time>_P35_<pid>_<sequence>.txt; distinct name because this is the vendor HAL bridge, not Faux123 PanVK.
- Exclusive no-follow creation; fallback to old MC7-Logs then host DM_TEMP, four attempts with five-second spacing when all fail. Logcat stays enabled. Existing 8 MiB process limit retained. No host output interception, no new privileges. Existing P34 FC tuning and crowd experiment preserved.
- Native Mali fork logs actual GPU properties after successful CreateDevice, plus existing startup policy and diagnostics. Not a complete copy of Faux123 WSI report: no vendor-internal swapchain metrics or full host replay log are captured. On-device storage and performance checks pending.
