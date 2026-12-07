# 3.1.9

- Fix: crash when leaving and entering levels very fast, the buffer players are now removed the moment the level scene closes, whatever way it was closed
- Fix: crash when the level was closed by another mod, the buffer players of a dead level are never used again
- Fix: the old buffer players are cleared before a new level starts loading, not after
- Fix: the panel is forgotten the moment it is destroyed, so a new scene that reuses the same memory can no longer reach a dead panel
- Fix: drawing glitches and crashes with the glass effect after the game window or graphics were reset, the saved background is checked before it is drawn

# 3.1.8

- The assist feels stronger again: the prediction time per click is higher and the search covers more delays
- Windows up to 120 ticks help like before, the extra time now starts growing from 60 ticks
- 360 and other very high values get much more search time, so the help reaches around half a second and you really feel it
- Slow frames no longer cut the search time so hard

# 3.1.7

- Fix: "prediction time limit hit" showed up on almost every click, the limit was counted from the moment you clicked, so the orb scan ate the time the real search needed
- Fix: wave, ship and the other vehicles barely helped with a big tick window, the time budget now grows with the window, so 360 ticks really searches the whole 360
- Fix: the simulation cap cut the search short near the top of the window, it no longer stops candidates close to 360 ticks
- Fix: a timed out orb scan no longer cancels the main prediction of the same click

# 3.1.6

- Hotfix: prediction time budget lowered and capped by frame time, checked every 4 simulated ticks, so high stages no longer stutter the game
- Control panel is wider and the default panel scale is now 1.0
- New ? button in the panel header explains every module of the current tab
- New EN / ES button in the panel header, the whole panel and the tutorial now speak English and Spanish
- Tutorial rewritten in both languages with new steps for the modes tab and spam assist
- Interface sounds for buttons, tabs and opening or closing the panel, on by default and switchable in the mod settings
- Fix: the buffer status pill in the panel header no longer sits under the EN / ES and ? buttons, it now ends before them
- Build: macOS builds no longer use link time optimization and every build job has a 40 minute timeout, so a stuck runner fails fast instead of hanging
- Build: a new push cancels the older unfinished build of the same branch

# 3.1.2

- New spam assist: hold your spam and the mod takes over the click at a steady rate, then gives control back when you stop
- New spam tab in the panel and spam settings in the mod settings, F7 turns spam assist on or off
- Trigger cps and quick start to choose how fast you must spam before the assist takes over
- Go straight keeps ship, wave, ufo and swing at the height you started spamming, wave path can also spam up or down at the wave angle
- Match speed spams at your own rate, perfectly even
- One tile per mode with its own on / off switch and cps, ufo spam climbs by default and ufo go straight levels it

# 3.1.0

- Click sounds reworked: a sounds button in the settings tab opens a glass panel with a pc tab and a mobile tab
- 20 click sounds in each tab, every sound has a press part and a release part synced with the tick assist delay
- Release sound switch and a volume bar from 0% to 200%, above 100% the bar turns red and the sound gets louder and more saturated
- All 40 sounds work on every device: windows, mac, android 32 / 64 and ios

# 3.0.7

- New click sound that plays on the exact tick the click is really delivered
- Click sound volume and click sound choice in the mod settings

# 2.32.0

- Orb buffer reworked: it scans the whole window for the orbs you are about to reach and takes the first one that a click really fires
- The click is delivered on the tick of contact, so a click made earlier in the air is no longer lost or half-ignored

# 2.31.0

- New orb buffer row in the stage tab under wave, with a switch and a line to set how many ticks (0 to 360) before an orb your click can be held back
- Works on every stage, is saved between sessions and is ignored by ship and wave, values over 120 ticks show a warning
