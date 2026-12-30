# Changelog

## 0.1.19

- Improved English interface: corrected and resized many dialogs and lists, added the plugin list's "Made by" column, and fixed several English wording and guide-icon issues.
- Philippine text reading now handles undesignated UTF-8 and occasional high bytes, shows normal-width Latin letters in the Philippine region, and wraps Latin program-guide text at spaces without changing Japanese mode.
- Program guide: local time is the default in Region Philippines; old program titles clear when a file or seek changes the program; favorite and guide settings fixes.
- EWBS: the warning bar now moves the video down instead of covering it, uses the Philippine area-name grouping, clears on a real reset, and stays off while playback is off.
- Initial Settings lists tuners before file and network drivers, and the last-used BonDriver is remembered; first-start playback choices include MPEG-2 decoder selection and Yadif deinterlacing.
- Playback reliability: channel-change, H.264 flush and MediaType, AAC-LATM/LOAS, and 33-bit PTS fixes; a plain message appears when an MPEG-2 decoder is unavailable.
- Windows 11 background playback throttling reduced; additional settings, recording, guide and SDK sample fixes.
- In the Philippines, all TV channels of a station are switched on after a channel scan, for example RPTV and One Sports.
- One AAC decoder now: FAAD2.
- Sound comes back by itself after a damaged signal.

## 0.1.0

- First public release: a fork of TVTest 0.10.0 develop (upstream 53a17dde) for ISDB-T in the Philippines.
- English and Japanese interface; Initial Settings for Language and Region.
- Philippine region: broadcast text reading, the program-guide time base and EWBS area names.
- EWBS emergency warnings with the Philippine area names.
- ARIB captions (with a separate caption plugin) and BML data broadcasting (with the TVTDataBroadcastingWV2 plugin).
- Known issues are listed on the help page.
