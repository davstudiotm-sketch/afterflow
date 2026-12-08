# 3.6.0

- Maintenance release: this version is about code organization, there are no gameplay or interface changes
- Code: the source is now split by folder, core (shared header, performance protection, safe mode), customization (click sounds, themes and colors) and spam (spam assist logic and its settings)
- Code: the theme table and the spam assist settings were moved out of main.cpp into their own headers
- Everything fixed in 3.5.5 and before is kept

# 3.5.5

- Performance: the glass backdrop reuses its render textures instead of creating and freeing five of them on every refresh, which removes most of the stutter caused by glass in menus
- Performance: the floating button glass skips its live refresh when the frame is already running slow
- Everything fixed in 3.5.4 and before is kept

# 3.5.4

- Fix: the floating button was duplicated, sometimes two, three or more, after entering or leaving menus and layers, the overlay is now reused when the scene already has one and any extra copy is removed, so there is only a single floating button to move and edit
- Everything fixed in 3.5.3 and before is kept

# 3.5.3

- Fix: interface sounds sometimes did not play in a level, in the pause menu or while screen recording, they now play on their own audio channel instead of the shared effects pool and reload themselves if the audio engine drops them
- Fix: the interface sound cooldown was shared between all sounds, so a tap right after a tab change could be skipped, it is now per sound
- New: the conf window opens with a bounce, pops when you change page and closes with a soft drop
- New: the click sounds window opens with a bounce, pops when you change set or pick a sound and closes with a soft drop
- Everything fixed in 3.5.2 and before is kept

# 3.5.2

- Fix: the buffer status pill in the header overlapped the preferences button, it now sits to the left of it
- Change: the prefs button is now called conf
- Everything fixed in 3.5.1 and before is kept

# 3.5.1

- Fix: safe mode now also blocks the percentage from being saved, normal and practice, a death at 3% or a finished level no longer counts while it is on
- Change: the safe mode button in the log header is bigger and highlighted, with its own colors for on and off
- Everything fixed in 3.5.0 and before is kept

# 3.5.0

- New: preferences panel, the "prefs" button in the header opens its own window with five pages, look (classic, glass or potato style, glow, interface sounds, panel and text size), colors (all themes), keys (panel, cycle stages, previous stage, spam assist, player clicks, click sound, performance protection), stages (the 13 stage keys) and system (performance protection, safe mode, terminal, update check, spam assist, click sounds, floating button on mobile)
- New: every key can be changed from the keys and stages pages, tap a row and press a key, esc cancels, backspace clears, a key that is already used by another action is refused and the log says which one
- New: safe mode, a button in the log header, when it is on a level you finish is not counted as completed, off by default
- Change: performance protection is now off by default, anyone who already had it saved keeps their value
- Change: potato mode stays off by default
- Change: the spam assist toggle key is now checked when another key is assigned, it was missing from the conflict check
- Code: main.cpp is being split into modules, the click sounds, performance protection and safe mode now live in their own files with a shared header
- Everything fixed in 3.4.9 and before is kept

# 3.4.9

- Fix: the game closing right when it opens for some players, every step of the mod startup now runs on its own and a failure in one of them is only logged instead of closing the game, the crash check now survives a crash folder path that cannot be converted to text, which failed on user names with special characters
- Fix: the terminal setting listener is only created on desktop, where that setting exists
- Fix: an automatic jump after respawning or starting a level, the held click was remembered across the reset and sent again, now the click state is cleared after the level resets, so you press once like in the normal game
- Everything fixed in 3.4.8 and before is kept

# 3.4.8

- Fix: a saw or spike that touched the player at the start of the prediction was ignored for the whole prediction, so a path that hugged the saw looked safe and the real player crashed into it, now such an object is only ignored while the player is still touching it and counts again as soon as the player leaves it
- Everything fixed in 3.4.7 and before is kept

# 3.4.7

- Fix: the delay search used to test every delay one by one from 1 upwards and ran out of time budget after the first 30 to 40 ticks, so a big window never reached further than about 0.1 seconds, now the search samples the whole window in steps and then refines down to the first delay that survives, so 360 ticks really reaches 1.5 seconds
- The same search is used by the wave, ship, ufo, swing and the orb buffer, windows up to 64 ticks are still searched one by one as before
- Every value from 0 to 380 now has its own time budget, search density and frame cap, growing smoothly, low values stay light, middle values behave as normal and the highest values search the longest
- Fix: performance protection no longer collapses the time budget of big windows after the search itself causes a late frame, the higher the window the less it can lower the budget
- Everything fixed in 3.4.6 and before is kept

# 3.4.6

- Fix: the orb buffer and the delay window now really reach as far as the number says, the prediction horizon used to be shorter than the window at high values (for example 360 ticks searched less than 1 second), so orbs and obstacles that came later than the horizon could never be used, now the horizon always grows with the window up to 428 ticks
- The same fix for the wave and for ufo and swing, whose horizon did not grow with a big delay, values up to 32 ticks (and the default wave stages) behave exactly as before
- Fix: after a long frame the prediction time budget was cut to 3 ms even with a big window, now that cut only applies to windows of 60 ticks or less, so a big window keeps the time budget it needs
- New click sounds: all 40 sounds are now thick, low pitched mouse and keyboard clicks (no more high pitched or toy like sounds), each one with its own press and release part, and the 20 sounds of the second set were renamed to match
- The sounds above 100% volume are still louder and more saturated
- Everything fixed in 3.4.5 and before is kept

# 3.4.5

- Performance protection can now be turned off and on directly: mod settings -> performance protection (on by default), or bind a key to the new "toggle performance protection" keybind and flip it from anywhere, the log says which state it is in
- Fix: potato mode no longer forces performance protection on, the setting is now the only switch, potato mode keeps its own capped time budget
- With performance protection off, the frame sampling is skipped completely and the protection scale is reset to normal, so nothing is lowered and nothing is measured
- The keybind conflict check knows the new keybind, so it can never share a key with another afterflow action
- Everything fixed in 3.4.2 and before is kept

# 3.4.2

- Fix: the build failed on Android and iOS with "no member named isEnabled in geode::Mod", the diagnostics now list the loaded mods with isLoaded, which works on every Geode version
- Fix: the update popup no longer appears again after the update is installed, the installed version is remembered and only a newer release is offered
- Fix: the "After Dav controls" popup now follows the English / Spanish setting like the rest of the popups
- Everything fixed in 3.4.1 and before is kept

# 3.4.1

- New setting "check for updates" (mod settings, on by default): turn it off and afterflow never asks github on launch, the log says the check is off
- The update popup now shows the changelog of the new release inside it, with a scroll if it is long, the text comes in the same github answer so it costs no extra request
- New "skip" button in the update popup (later / skip / update): a skipped version is not offered again, the next newer one is, turning "check for updates" off and on forgets the skip
- The update popup follows the English / Spanish button
- New "diagnostics" button in the settings tab: copies the version, game and geode versions, device and screen, the settings, the enabled mods and the last 60 log lines to the clipboard, so a bug report has everything in one paste
- If the last session ended in a crash, the main menu now says so once and offers to copy the diagnostics, the diagnostics also include the top of the newest geode crash log
- New potato mode (mod settings, off by default) for low end devices: glass, glow and the floating button glass are forced off, the live panel refreshes 2.5 times less often and the prediction time budget is capped, your saved glass and glow choices are kept and come back when you turn it off
- The style cell in the settings tab now cycles classic, glass and potato
- New performance protection (mod settings, on by default): when the game drops frames while the assist is searching, the search budget is lowered at once and comes back slowly when the frames recover, potato mode always uses it
- Everything fixed in 3.3.1 and before is kept

# 3.3.1

- Fix: random crash in the middle of a level (the game aborted with a memory error while clearing the player collision log), the prediction now never keeps a pointer to a game object that could already be gone
- The objects the prediction touches while it simulates are now kept alive until it puts them back, so a restore can never write into freed memory
- The ghost players no longer keep raw object pointers copied from the real player, they are cleared before every full state copy and before the ghost is removed, so the game can never release an object the ghost did not own
- Leaving a level in the middle of a prediction now restores everything first, then removes the ghosts
- Fix: the update check failed with http 403 on every device, Geode sends no User-Agent by default and GitHub rejects API requests without one, the check and the download now send one
- The log now shows the error code first ("update check failed: http 403") so it is not cut off in the panel
- This is the first update meant to arrive through the automatic update popup
- Everything fixed in 3.3.0 and before is kept

# 3.3.0

- New automatic update checker: when the game reaches the main menu, afterflow checks the latest GitHub release and, if a newer version is out, shows an "update" popup
- Press update to download the new package with a progress bar, it is installed on the spot and the game restarts by itself, press dismiss to keep playing and be asked again next launch
- The right package is picked for your game version automatically (GD 2.2091 or GD 2.2081)
- The check runs in the background, once per launch and at most every 10 minutes, if there is no internet or GitHub is down nothing happens and the game is never blocked
- Fix: release tags like 3.3 or v3.3 are now understood as 3.3.0, so a short tag can never trigger a fake update or hide a real one
- Everything fixed in 3.2.0 and before is kept

# 3.2.0

- The tick limit is now 380, for stage delays, per mode delays and the orb buffer window
- Much more help at high values: every number from 0 to 380 now has its own help level, so there is no flat zone and no value falls back to a weaker search than the one before it
- At 380 ticks the search tests every single delay in the window and its time budget is about 4 times bigger than before, the help is now really around half a second or more
- Fix: random values below the maximum (like 137 or 251) could stop helping by themselves, the search gave up after 4 identical crashes and ran out of time before reaching the top of the window, both limits now grow with the value
- Fix: the time budget was stuck at the same level from 180 ticks up, so 200, 300 and 360 searched the same, it now keeps growing with every tick
- Fix: the orb buffer scan got no extra search time when only the orb buffer was on, big orb windows timed out and the click was left alone
- Fix: ground modes with a per mode delay used the stage delay to size the prediction horizon, they now use their own delay
- Fix: the simulation cap could cut the search near the top of the window on fast tick rates, it is now doubled
- New highlighted advantage readout in the stage tab, it shows how many seconds of help you have, for example 120 ticks shows advantage 0.50s and 12 ticks shows advantage 0.05s, it turns red over 120 ticks and it follows the English / Spanish button
- Fix: changing the stage or any value inside a level (2, 4, 8, 16, 24, 32, 40, 80, raw, C1, C2, C3, C4, mode delays, orb buffer) did nothing and the game felt vanilla until you restarted the level, every change now applies on the spot
- Fix: the buffer players could be lost in the middle of a level and were only created again when the level restarted, they are now rebuilt automatically on the next click, on resume and on every stage change
- Fix: a stage change now fully re-arms the assist, pending clicks, the rapid click counter, the prediction timers and the search state are cleared so nothing stale survives the change
- Everything fixed in 3.1.9 and before is kept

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
