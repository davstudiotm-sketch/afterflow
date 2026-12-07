# v3.1.3 (After Dav V3) - SPAM ASSIST FIXES
- **glass flicker fixed.** the spam tab redrew all its glass shapes and rewrote all its labels every 0.2s. it now redraws only when a value changes, and labels are only touched when their text changes.
- **ufo.** spam assist no longer holds the ufo level, which is why it barely reacted. it now clicks at the ufo cps (24 by default) so it climbs as fast as you would. new setting `ufo go straight` brings the old level flight back.
- **swing.** the level flight was flipping too late and too rarely, so it zigzagged wide. it now reads the gravity direction and flips as soon as the swing heads away from the starting height, so it stays flat.
- **cube, ball, robot and spider (orbs).** these modes were off by default and used a low rate. they are now on and default to 30 cps, so every orb in a chain gets a fresh press.
- **easier takeover.** the default trigger is 6 cps (was 8).
- the first launch of 3.1.3 resets the spam cps values, the mode switches and the trigger to the new defaults once.
- bumped version to `3.1.3` (mod.json, version.txt, CMakeLists.txt).

# v3.1.2 (After Dav V3) - SPAM ASSIST
- **new spam assist.** spam the click button fast enough and the mod takes the button over, clicking at a steady rate you choose on the 240 tps tick grid. stop spamming and the control goes straight back to you, with your finger's real state restored.
- **new `spam` tab** in the control panel (the panel is a bit wider to fit it). it has the master switch, `quick start`, `go straight`, `match speed`, `trigger cps`, `hold per click`, `wave angle`, `wave path`, and one tile per mode (cube, ship, ball, ufo, wave, robot, spider, swing) with its own on / off and its own cps. a live line shows what it is doing.
- **go straight.** ship, wave, ufo and swing hold the height they started spamming at, so you fly flat. wave can also spam ascending or descending at an angle from 5 to 35 degrees.
- **spam detection uses the median gap** between your last clicks, so one slow or stray click does not hold back the takeover or end it.
- **exact rhythm.** the click rate is spread over the 240 tps ticks with carry-over, so 13 or 17 cps average exactly 13 or 17 instead of rounding to a fixed tick count. every click has at least one pressed and one released tick.
- every mode has its own cps (alt flow only had five). it follows player 1 and player 2 clicks.
- while spam assist is on the click it sends skips the prediction buffer, and any pending buffered input is dropped when it takes over.
- new keybind `toggle spam assist` (default F7), and all spam options also appear in mod settings.
- bumped version to `3.1.2` (mod.json, version.txt, CMakeLists.txt).

# v3.1.1 (After Dav V3) - BUTTON FIXES AND MOBILE KEYBINDS
- **hide button fixed.** with `floating af button` or `button in all modes` on, the button stayed visible when you turned hide on, because the option was only read when the pause menu button was created. it now hides the floating button, the button in all modes and the pause menu button, and applies live. the touch area stays active so you can still drag it and open the panel.
- **only one af button.** with `floating af button` on there were two buttons, the floating one plus the pause menu button or the one in all modes. now the floating button is the only one, and the other two are not created while it is on. turn it off to get the pause menu button and `button in all modes` back. changing it removes or restores them on the fly.
- `floating af button` is now on by default.
- **keybinds on mobile (external keyboard).** the existing keybinds are now available on android and ios in mod settings -> keybinds: `cycle stages`, `control panel` and one key per stage (`tight`, `quick`, `steady`, `flow`, `deep`, `wide`, `max`, `ultra`, `raw`, `custom 1` to `custom 4`). bind `raw` to get a key that turns the assist off.
- **new keybinds** (all platforms): `player 1 click`, `player 2 click`, `previous stage` and `toggle click sound`.
- the click keys go through the assist exactly like a real click, so tick assist, wave, ship and the orb buffer all work with them. the release is only sent if its press was sent first.
- binding a key that is already used by another afterflow keybind is reported by the key capture.
- no comments added to the source.
- bumped version to `3.1.1` (mod.json, version.txt, CMakeLists.txt) and the package name to `V3-1-1`.

# v3.1.0 (After Dav V3) - 40 CLICK SOUNDS, GLASS SETTINGS, WAVE AND SHIP FIX
- **20 new click sounds.** 10 more for pc (`silver`, `cream`, `tactile`, `typewriter`, `low`, `trackpad`, `button`, `dome`, `bar`, `optical`) and 10 more for mobile (`glass`, `tick`, `wood`, `bubble`, `cap`, `shutter`, `ios key`, `snap`, `drop`, `feather`). each one has its own press, release and saturated versions, 80 new wav files in total, so every set now has 20 sounds.
- the new sounds are built from layers: a sharp contact transient, the body of the switch or the screen, and a short resonance, with no long tails.
- **sounds panel redone in glass.** it now has a `pc` / `mobile` tab switch instead of two stacked lists, opens on the set of the current device, and shows the 20 sounds of one set in a 5 x 4 grid with bigger glass tiles. picking a sound still plays the press and the release as a preview.
- **settings tab header cleaned up.** the buttons are taller and rounded in glass, the long `custom click sounds` label is now `sounds`, and `click sound` and `button` light up with the accent color when they are on. on pc the buttons no longer leave a gap where the mobile buttons would be.
- the setting tiles and their `-` / `+` buttons use rounder, brighter glass with more breathing room.
- **one sound library for every device.** the pc and mobile sets are merged into 40 sounds and any of them can be used on windows, mac, android 32 / 64 and ios. the panel keeps the `pc` and `mobile` tabs only to group them (20 each), and the sound you pick is the one that plays, on any platform.
- `pc click sound` and `mobile click sound` were replaced by a single `click sound choice` setting (1 to 40, 1 to 20 pc style and 21 to 40 touch style). the old choice is not carried over, so the default is sound 1.
- no comments added to the source.
- **wave and ship fix, no limit on ticks.** the 360 tick range stays for every mode, wave and ship included. what changed is how the search behaves with high values.
- wave and ship used a time budget that went down when a frame was slow, so the same click could be corrected one time and left alone the next. for these two modes the budget is now fixed to the one you set and does not shrink with the frame time.
- with a high delay the search for wave and ship (several simulations per candidate) ran out of time before reaching a safe tick. above 40 ticks the time budget now grows with the delay, up to 3 times, the same way it already did for the other modes above 120.
- the `wave` tile in the `modes` tab now works. before, its ticks were ignored and the wave always used the stage value.
- bumped version to `3.1.0` (mod.json, version.txt, CMakeLists.txt) and the package name to `V3-1-0`.

# v3.0.8 (After Dav V3) - REAL CLICK SOUNDS, HOLD AND RELEASE
- **all 20 click sounds were redone.** the old ones sounded like random tones, so they were replaced with short, dry clicks built from a sharp contact transient plus the body of the switch or the screen. no long tails, nothing tonal.
- **pc set:** `mouse`, `gaming` mouse, `old mouse`, and keyboard clicks `blue`, `red`, `brown`, `membrane`, `laptop`, `thock` and `topre`.
- **mobile set:** screen touches (`finger`, `nail`, `soft`, `stylus`, `haptic`), virtual keyboard taps (`key tap`, `pop`), plus a mouse click, a `blue` switch and a `laptop` key.
- **hold and release sounds.** every sound now has two parts: the press (when the click starts) and a lighter release (when the click is let go). the release plays on the exact tick the release is really delivered, so it follows the tick assist delay the same way the press does. it only plays after a press that made a sound, so respawns and stage changes do not make stray release sounds.
- new `release sound on / off` button in the `custom click sounds` panel and the same switch in mod settings (`release sound`, on by default). the release uses the same volume bar, including the louder saturated sound above 100%.
- the saturated versions used above 100% were regenerated for the new sounds, press and release. missing files still fall back to the press sound and then to the built in click.
- the old sound files were replaced: 80 wav files now (`afterflow-pc-XX`, `afterflow-pc-XX-up`, `afterflow-touch-XX`, `afterflow-touch-XX-up` and their `-hot` versions). windows, mac, android 32 / 64 and ios use the same files and the same hooks.
- no comments added to the source.
- bumped version to `3.0.8` (mod.json, version.txt, CMakeLists.txt) and the package name to `V3-0-8`.

# v3.0.7 (After Dav V3) - CUSTOM CLICK SOUNDS
- **the custom file option is gone.** `sound file` and the `custom click sound` path setting (`click-sound-file`) did not work as a file picker, so they were removed. the click sound input itself is untouched: it still plays on the exact tick the click is delivered, in sync with the tick assist delay.
- **20 new click sounds.** 10 pc clicks (`mouse`, `blue`, `soft`, `razor`, `thock`, `arcade`, `bubble`, `pen`, `wood`, `blip`) and 10 mobile touch clicks (`glass`, `pop`, `bubble`, `tick`, `water`, `key`, `snap`, `marimba`, `thump`, `spark`). they are bundled wav files (`afterflow-pc-01.wav` to `afterflow-pc-10.wav` and `afterflow-touch-01.wav` to `afterflow-touch-10.wav`), so they work the same on windows, mac, android 32 / 64 and ios.
- **new `custom click sounds` button** in the settings tab header (where `sound file` was). it opens a panel in the same style as the main one, with the pc sounds, the mobile sounds and the volume bar. tapping a sound picks it and plays it once as a preview. the pc set is the one used on windows and mac, the mobile set is the one used on android and ios, and the panel marks which one plays on the current device. tap the `x` or outside the card to close it.
- **volume goes from 0% to 200%.** the bar can be dragged, and `-` / `+` move it in steps of 5%. its colors follow the value: at 0% it is the panel accent color at 50% opacity, it gets fully opaque and fades into yellow up to 100%, and from 100% it fades into red up to 200%. the knob and the percentage use the color of the current value.
- **above 100% it is louder and more saturated.** the volume does not just go past the limit: from 101% the click switches to a saturated version of the same sound (`afterflow-pc-XX-hot.wav` / `afterflow-touch-XX-hot.wav`) and layers it on top of itself, so 200% hits much harder than 100%. if a saturated file is missing it uses the normal one, and if no file can be found it uses the built in `afterflow-click.wav`.
- new settings in mod settings: `pc click sound` and `mobile click sound` (1 to 10, same value as the panel). `click sound volume` now goes from 0 to 2.0 (0% to 200%), keeping the saved value.
- the click sound can never throw or crash a click: every play is guarded, and the log shows `click sound file not found` once if nothing can be played.
- source cleanup: removed every leftover comment from the project (the build tools and `.gitignore`). no comments added.
- `README.md` and `about.md` now describe the click sounds.
- bumped version to `3.0.7` (mod.json, version.txt, CMakeLists.txt) and the package name to `V3-0-7`.

# v3.0.6 (After Dav V3) - TICK ASSIST FIX, CLICK SOUND
- **tick assist fixed on rotated and round hitboxes (saws).** the prediction tries to find a tick where you do not die, but it did not work well when a hazard was rotated or round, like a saw. the check that ignores hazards you are already touching at the start of the prediction used the plain bounding box of the object, which is much bigger than the real hitbox when the object is rotated or round, so hazards that were close but not touching were treated as harmless and the chosen tick could kill you.
- that check now uses the real shape: a circle for saws and round hazards, and a rotated box for objects at any angle (not only 90 degree turns).
- **new: click sound.** plays a sound at the exact moment the player receives the input in the game: the cube jumps (normal and upside down gravity), the ufo flaps, the wave changes direction, the ship starts to thrust, and so on for every mode. it follows the predicted delay, so with a delayed click the sound plays when the click really starts, not when you touch the screen. when a click goes through right away, it plays right away.
- the stage tab is not touched: in the settings tab there are two new buttons in the header, `click sound on / off` and `sound file`. the switch is also in mod settings (`click sound`), together with `click sound volume`.
- **custom sounds.** `sound file` opens the mod settings where `custom click sound` takes the full path to your own ogg, mp3 or wav (quotes around the path are ignored). if it is empty or the file is gone, the built in mouse click (`afterflow-click.wav`) is used. turning the sound on plays it once as a preview.
- supported formats for the custom sound: `ogg`, `mp3` and `wav`. `m4a` is not supported (convert it to mp3 or ogg first).
- changing the stage while holding a click does not play the sound again.
- the click sound is safer on every platform (windows, android 32 / 64, ios, mac): it only plays if the sound file really exists, falls back to the built in click when the custom file is missing, and can never throw or crash a click. the log shows `click sound file not found` once if no file can be used.
- fixed the build on GD 2.2091 (windows, mac, ios, android 32 / 64): the custom sound setting is now a text path instead of a file picker setting, which did not compile on Geode 6. the built in click is now found through the game's resource search paths, like the logo and the fonts.
- bumped version to `3.0.6` (mod.json, version.txt, CMakeLists.txt).

# v3.0.5 (After Dav V3) - PREDICTION CRASH HOTFIX
- **fixed crashes and freezes while playing.** a single prediction run could take much longer than the click budget (long windows up to 360 ticks, many simulations in a row), because the budget was only checked between simulations. every simulation now stops on its own when the click time limit is reached, and the click is left alone instead of being half predicted. the log shows `prediction time limit hit, click left alone`.
- a simulation can no longer run past 900 ticks in total.
- if anything inside the prediction throws, the ghost players, the touched objects and the pending inputs are reset and the click goes through normally instead of bringing the game down.
- the prediction is skipped when the level layer is not attached to a scene or the buffer players are detached.
- `no save` and `prediction budget hit` are normal log lines (the click had no safe delay, or the search ran out of time), not errors.
- bumped version to `3.0.5` (mod.json, version.txt, CMakeLists.txt).

# v3.0.4-beta (After Dav V3) - CRASH HOTFIX (PRE-RELEASE)
- **fixed crashes when pressing the button to open the panel.** the floating button used to open the panel right inside the touch event, which also paused the game and rendered the scene in the same call. it now hands the open to the next frame and only then pauses and opens.
- the glass backdrop is captured a moment after the panel starts opening instead of in the middle of the open, and it is skipped during scene transitions, with null checks on every render texture step.
- the glass shaders are rebuilt if the graphics context was lost (for example after the app comes back from the background) instead of being used with dead handles.
- the auto pause when opening the panel in a level is skipped if the level is not attached to the running scene or the scene is changing, and the resume applies the same check.
- the glass batch and the launcher position no longer dereference a missing node.
- bumped version to `3.0.4-beta` (mod.json, version.txt) and `3.0.4` (CMakeLists.txt).

# v3.0.3-beta (After Dav V3) - CUSTOMIZATION UPDATE (PRE-RELEASE)
- **more interface colors.** 9 new themes (`teal`, `sky`, `indigo`, `magenta`, `coral`, `gold`, `forest`, `cyan`, `ember`), 24 in total. the theme strip in the settings tab got tighter so all of them fit in one row. the custom color pickers in mod settings still work on top of any theme.
- **floating button customization (android and ios).** new options in the mobile section: `floating button opacity`, `floating button size`, `floating button glow`, `custom button color` and `floating button color`. they apply live and work with both the glass and the classic look.
- **show / hide the floating button from the menu.** the settings tab of the panel now has a `button on` / `button off` switch for the floating af button, and a `button look` shortcut that closes the panel and opens the mod settings where all the button options are.
- **button in all modes.** new mobile setting `button in all modes`: the small draggable af button stays on screen in menus and levels, not only in the pause menu. it keeps the same saved position, the `hide pause button` option and the `long phone mode` edges. with it on, the pause menu does not add a second button.
- the button margin now scales with the button size, so a bigger or smaller button still reaches the edges.
- bumped version to `3.0.3-beta` (mod.json, version.txt) and `3.0.3` (CMakeLists.txt).

# v3.0.2 (After Dav V3) - LONG PHONE MODE
- **long phone mode.** new setting in the mobile section of the mod settings (`long phone mode`, off by default). with it on, the floating af button and the pause menu button ignore the notch and rounded corner safe area and can go flush against every screen edge, so phones with a longer screen or a bigger cutout can park them right in the corner.
- the saved button positions are relative to the area the button can use, so switching the mode moves a saved button proportionally instead of losing it.
- bumped version to `3.0.2` (mod.json, version.txt, CMakeLists.txt).

# v3.0.1 (After Dav V3) - ORB BUFFER WARNING
- **orb buffer warning.** turning the orb buffer on now shows a warning that it has bugs and does not work in some cases. the popup has `ok` and `don't show again`, and a button in the top left corner (`ES` / `EN`) that switches the warning between english and spanish.
- small performance pass: the delay search and the orb probe reserve their lists up front instead of growing them.
- no comments added to the source.
- bumped version to `3.0.1` (mod.json, version.txt, CMakeLists.txt).

# v3.0.0 (After Dav V3) - CLEAN SOURCE, REDONE BY HAND
- **everything that was made with ai has been redone by hand, by a human.** all ai-generated notes, comments and debug prints were removed from the source and the project files, so the code is clean now. sorry for the inconvenience.
- bumped version to `3.0.0` (mod.json, version.txt, CMakeLists.txt).

# v2.32.0 (After Dav V2) - ORB BUFFER FIX, 360 TICKS FIX, FONT SCALE 200%, GLASS FLOATING BUTTON
- **orb buffer fixed.** with the switch on it barely did anything, and when it did there was a short delay and nothing else. the cause was in the orb picker: it only accepted an orb the ghost passed right through the middle of, it measured the click from the point of closest approach (after the orb was already touched) and it needed the ghost to survive the whole prediction horizon after the orb, so almost every real orb was rejected. the buffer now has its own picker (`bufferOrb`): one scan of the whole window without a click lists every orb the ghost reaches by itself, in order; then the click is tried on the tick of contact (and up to 3 ticks after) for the earliest orb that really fires and does not kill within 12 ticks. the first orb that works wins, up to 4 orbs are tried, and if none works the click goes through as before (and falls back to `orb align` when that setting is on).
- the scan no longer stops when the ghost lands, so with a big window it also sees orbs that come after a landing (before, the scan ended 2 ticks after touching the ground).
- the explain log (`orb buffer: orb 1 of 2 reached at 14t, click +14t -> 240t`) shows which orb was picked and when, or that no orb in the window worked.
- **ticks up to 360 fixed.** the limit was already 360 in the sliders and the saved values, but the click could not use it: the delay search tried every delay from +1 upward and the per click time budget (about 6 to 8 ms) ran out around +40 to +100 ticks, so a 360 tick stage or mode ended with `prediction budget hit` and the click was left alone. the search now tries the first 40 delays one by one and the rest in steps (about 80 simulations for 360 instead of 360), then walks a hit back down tick by tick so the smallest working delay is still the one used. this applies to cube/ball/swing, ufo, robot, spider, ship and wave.
- windows over 120 ticks also get a bigger time budget per click (up to 3x), because the same prediction has to look further ahead. the 120 tick warning stays.
- **font scale goes up to 200%.** the `font scale` setting and the `+` / `-` steppers in the settings tab now stop at 2.0 instead of 1.2 (default stays 1.2, minimum 0.8). the panel text follows it everywhere.
- **glass floating button.** the floating af button (android and ios) is now a see-through frosted glass disc with the logo on it: in menus it blurs and refracts the scene behind it (the same liquid glass renderer as the panel, refreshed 4 times a second), and in a level it uses the flat polygon glass so nothing is captured while you play. new setting `glass floating button` (default on).
- **glass on / off from the button.** long press the floating button for about half a second to switch its glass look on or off right there (the button pulses and the log says `floating button glass on/off`); the long press does not open the panel. with glass off the button goes back to the classic logo with its glow. the same switch is in mod settings.
- the floating button is rebuilt whenever the deck is rebuilt, so it follows theme and accent color changes now.
- bumped version to `2.32.0` (mod.json, version.txt, CMakeLists.txt).

# v2.31.0 (After Dav V2) - UPDATED, NEW: ORB BUFFER
- **NEW: orb buffer line.** the stage tab has a third row under `wave`, highlighted in gold, with its own on/off switch and its own 0 to 360 tick slider (`-5 / -1 / +1 / +5` buttons, typed value and drag bar, same as the other rows). it is independent from the selected stage, so it works on built-in and custom stages alike.
- **orb assist uses that window.** with the switch on, a click up to that many ticks before an orb is held back and delivered on the tick that actually hits the orb (cube, ball, ufo, robot, spider and swing, never ship or wave). it also works while grounded, and it does not need the old `orb align` setting. with the switch off nothing changes from before.
- the switch and the tick value are saved between sessions and included in config import/export (`orbBufferEnabled`, `orbBufferTicks`). the 120 tick warning also applies to this row, and the line is dimmed while the selected stage is `raw`.
- the stage rows moved up a little and the key button moved to the stage name row to make room.
- bumped version to `2.31.0` (mod.json, version.txt, CMakeLists.txt).

# v2.30.0 (After Dav V2)
- **new `ultra` stage.** added after `max` and before `raw`: 80 ticks in all modes and 40 ticks in wave, double what `max` gives. it shows in the stage track, can be selected like any other stage, and has its own keybind (`stage: ultra`) in mod settings. `raw` is now the last built-in stage, so the position counter reads `xx/13` and a saved stage index that pointed at `raw` now points at `ultra` until it is picked again.
- bumped version to `2.30.0` (mod.json, version.txt, CMakeLists.txt).

# v2.29.3
- **credits order.** the in-game credits now list `prsevend` first as the original creator who built the mod, and `Dav` second as the modified version (limits and other changes). the credits card is taller to fit the extra row. `README.md` and `about.md` credits follow the same order.
- **new mod id: `after.dav`.** the id changed from `afterflow.prsevend` to `after.dav` in `mod.json`, the release workflow, the purge script, the check tools and the build comments, so release files are now named `after.dav.geode`. settings saved under the old id do not carry over, and this build no longer collides with the original mod.
- bumped version to `2.29.3` (mod.json, version.txt, CMakeLists.txt).

# v2.29.2
- **in-game name is now `After Dav`.** the brand wordmark on the control panel, the first-launch controls popup, the tutorial text, the credits subtitle, the update dialogs, the copied log text, the toast on load and the terminal window (banner, title and log prefix) all say `After Dav` instead of `Afterflow`. the mod itself still shows up in geode as `DavMod` by `DavStudio`.
- internal ids, resource names, file names and the mod id (`afterflow.prsevend`) are unchanged on purpose so saved settings and resources keep working.
- bumped version to `2.29.2` (mod.json, version.txt, CMakeLists.txt).

# v2.29.1
- **credits.** added `Dav` as the first entry of the in-game credits screen (settings tab -> credits), labeled "creator of this version", and added the name to the credits sections of `README.md` and `about.md`. the existing credits were left as they were.
- **custom tick limit raised from 240 to 360.** custom stage delays and the per-mode tick values can now go up to 360 ticks, and the hold statistics clamp at 360 too. the warning shown above 120 ticks is unchanged.
- **update check disabled for now.** the updater pointed at the original repository, so a newer version there made the game offer the original package instead of this build. the check is controlled by `UPDATES_ENABLED` in `main.cpp` and stays off until the update urls point at this fork's own repository.
- **crash hardening, no behavior change.** the ghost layer sweep can no longer loop forever or touch a null child, `sendButton` ignores a missing play layer, and the descendant search skips null children.
- bumped version to `2.29.1` (mod.json, version.txt, CMakeLists.txt).

# v2.29
- **the tab row was the thing that never got smaller.** `log / stage / modes / settings` is laid out every time the page changes, and that pass pinned the labels at scale 1, throwing away the size they were built with - so the tab row drew at roughly 2.5x everything else on the panel and ignored the font scale setting completely. it now uses a real constant (0.44 of the display font) and follows the font slider like the rest of the ui, and the page title inside the card came down to 0.18 with it.
- **all panel text is 20% smaller.** every label in the deck was multiplied by a hidden 1.25x boost that only existed to keep the old look when the font slider moved, and that boost was the single biggest reason the ui read as too large. it is gone: the font scale setting now means exactly what it says.
- **the settings page got its hierarchy back.** the row labels (`glow`, `panel`, `font`, `style`), their values, the `theme` caption, the `+` / `-` steppers and the `import` / `export` / `tutorial` / `credits` buttons were all as loud as the page title, so the page read as one block of equally big text. they now sit at 0.32 of the body font and the caption at 0.18 of the display font, which keeps them at or under the page title (the display font is about 1.6x the body font per scale unit, so the old numbers were much closer in size than they looked).
- **the panel title follows the page.** every page of the deck now carries the same title in the same spot, and the title changes with the page (`log`, `stage`, `modes`, `settings`), so the card header reads the same way everywhere. it is a small caption rather than a second heading: it never gets wider than the highlight pill above it, and it follows the font scale setting like the rest of the text.
- **the panel scale grows the whole ui.** the ceiling of the panel scale setting sat right at the size of the screen, so past about 105% the panel could not get any bigger and nothing followed it. the limit now leaves room for the full 120%, so every control, card and label inside the deck scales with the panel, and the floating launcher follows it too.
- **mobile sizing.** on phones the deck now uses the whole safe area (100% instead of 97%) and the type is 93% of the desktop size.
- **the scale sliders stop at 120%.** both the panel scale and the font scale now go from their minimum up to 120%, and the font keeps the size it always had at the default setting.
- **the purple themes keep the stock logo.** `violet`, `grape` and `classic` sit right on the color of the logo art, so the mark stays in its own colors there instead of being flattened into the accent color.
- **glass carries the theme.** in glass mode every frosted surface is mixed with the accent color of the active theme, so each theme reads differently.
- **the credits are glass too.** the credits sheet is a frosted surface in glass mode instead of a flat card.
- **credits.** `sevend` is now `flsyze`, and `bare` joined for the liquid glass style.
- **crash fix.** the panel could crash the game when a scene was replaced while the overlay was still being set up: the mod walked the child array of a scene that was already destroyed, and cocos2d's `CCArray::objectAtIndex` does not bounds check, so it read freed memory. the overlay is now tracked by the mod itself instead of being searched in the scene, and a scene is only ever touched while a scene event guarantees that it is alive.
- **orbs are not tapped twice.** the game fires every orb you are touching again when the button is pressed (the click orb boost). the mod only sends one press to the real game, but its own retap - the extra click the smart modes try inside the simulation - fired the same orb a second time, so the ghost jumped where you do not and dash orbs and the ufo became impossible. the boost now only belongs to the press the real game sees and happens at most once per orb.
- **orb buffering and the orb tab are gone.** the `modes | orbs` sub-tab and the whole orb buffering feature were removed: there is no longer an `orb buffer` setting, no per-orb tick window and no buffered click that waits for an orb to activate. the ghost still runs the real orb physics, so the orb alignment (the click that lands exactly on an orb) keeps working.
- **orb fidelity.** the ghost now walks orbs with the same rules the game uses for the player. the ring bookkeeping that decides whether an orb may fire is copied from the real player into the ghost before every simulation, so the ghost no longer re-jumps orbs the player already used and it keeps the click-orb boost a real press produces on an orb it is still touching. the mod used to block that second jump itself and to fake a click on every orb it touched, which is why orb runs only looked roughly right while normal ground and slope movement was exact.
- **one input source.** the orb path now uses the same simulated input schedule as every other path. the extra "click the orb" candidate, the delayed click variants and the auto-click are gone, so a click only ever happens where the schedule puts it.
- **glass ui.** the panel can render as frosted liquid glass now: a superellipse lens with exponential refraction, a 13 tap separable blur of the scene behind the panel, edge glow, a hover lift and a press squash. it is a port of the liquid glass renderer from the community fork (pr #35), and it is gpu only - the backdrop is captured into a render texture, nothing is written to disk or sent anywhere. when the shaders cannot be built on a machine the panel falls back to a flat polygon approximation of the same look instead of drawing nothing.
- **style switch.** new `ui-glass` setting (default off, so nothing changes for anyone who does not ask for it) and a fourth cell in the settings tab, `style  glass` / `style  classic`. tapping it flips the whole panel live and re-captures the backdrop; the glow, masks, shadows and every other surface follow it.
- **draggable highlight.** grab the accent pill in the panel header and pull it left or right: it rides your finger and the page switches the moment it crosses a tab, so you can scrub through log, stage, modes and settings in one gesture. the bar itself never reorders — it always reads `log, stage, modes, settings`.
- **the logo takes the theme.** the app icon in the panel header, the floating launcher and the pause button are recolored by a small shader from the active accent color, so they follow a theme switch or a custom accent color live instead of shipping one recolored png per theme. the art keeps its own shading (the tile, the frame, the cross and the cursor all scale with the theme), and if the shader cannot be built on a machine the logo keeps its stock colors.
- **mobile.** the panel uses more of the screen (97% of the safe area instead of 86%) and can grow past the desktop size cap, and the whole ui font is 9% larger on android and ios on top of the font scale setting.
- **gd 2.2081 support.** the same tree builds against the geode 5.x line now, so 2.2081 gets its own package with every platform. the source picks the matching api through a build time flag: the scroll hook, the tick inputs, the update timeout and the play layer init all use the 2.2081 signatures there. the only thing the 2.2081 build does not have is the used-ring bookkeeping the 2.2091 bindings expose, so the orb fidelity fix stays a 2.2091 thing.
- **the updater picks the right package.** a release carries one package per game version and the in-game update now downloads the one that matches the game the build was made for, so a 2.2081 install never pulls the 2.2091 package.
- bumped version to `2.29.0` (mod.json, version.txt, CMakeLists.txt).

# v2.2.81
- **scroll fix.** the panel used to take the mouse wheel even when it was closed, which is why scrolling stopped working once afterflow was installed. the overlay is only the mouse delegate while the panel is actually open now, so the level list, the editor and the rest of the game scroll normally again.
- the log scrolls on every tab, and the wheel works from anywhere over the panel instead of only over the log rows.
- **orb buffering.** an airborne click that would have missed now waits for the orb it was aimed at: the click is held and dropped on the first tick where it actually activates a ring and the ghost is still alive. new `orb-buffer-enabled` toggle and `orb-buffer-ticks` window (default 24 ticks, 1 to 60).
- **editor.** the panel, its keybinds and the buffering are fully disabled while the editor is open, and everything comes back when you leave it. a playtest started from the editor runs as a normal play level, buffer included.
- **stage keys.** every stage can have its own keybind now: `keybind-stage-tight` through `keybind-stage-raw` for the eight built in stages and `keybind-stage-c1` to `keybind-stage-c4` for the four custom slots. they are unbound by default, so nothing changes until you set one. press a key anywhere to jump straight to that stage instead of cycling with f6, and custom slot keys stay dead while that slot is empty. stage keys are read straight off the key press instead of going through the settings event, so the new delay is active on the very next input, and the `raw` stage can be selected from its key too (it used to be skipped because it counts as disabled).
- the stage tab shows a `key` button next to the hint line with the current stage's key on it. tap it and the panel waits for a key press, then binds that key to the stage. keys already used by afterflow (cycle, control panel or another stage) are refused, esc cancels and backspace clears the binding. keys are ignored in the editor, the same as the cycle key.
- bumped version to `2.2.81` (mod.json, version.txt, CMakeLists.txt).
- built against geode `6.0.0` for geometry dash `2.2091` (mod.json `geode` and `gd` fields bumped). the keybind settings are written through the new v3 keybind setting api, the panel's scroll hook returns a bool, the tick inputs use `unfocus`, the update download timeout is an `asp::Duration` and the game hooks use the 2.2091 signatures.

# v2.2.7
- **rolled back to 2.2.5.** the whole gameplay side is the 2.2.5 code again. the prediction, the ghost players, the click buffer, the wave handling, the budgets and the sweep are all the exact 2.2.5 functions, so it plays like 2.2.5 again.
- **kept the modes tab.** the panel has a fourth tab now, one tile per game mode with the mode icon, the current ticks under it, `-5` / `+5` on the top row, `-` / `+` on the bottom row, tap the tile to put that mode back on auto and `all auto` to clear every mode. wave still follows the stage ticks.
- a mode set to auto uses the stage ticks, so nothing changes unless you tune a mode.
- **mobile.** the overlay is no longer built while a scene transition is running, the panel waits for the real scene the same way 2.2.6 did, and it hides itself while a geometry dash popup is open so its touches stop fighting the alert.
- **mobile.** buffer players that fail to create now turn buffering off for that level instead of walking a null pointer, the collision logs and the ghost player are null checked, and the ios build no longer overrides the player effect calls ios does not have.
- **update check.** version.txt alone no longer triggers the update popup, the release tag for that version has to exist too, so a bumped version.txt with nothing published yet waits until the tag is pushed.
- bumped version to `2.2.7` (mod.json, version.txt, CMakeLists.txt).

# v2.2.4

- **fix: ios crash at the end of the loading bar.** the panel was being built from `CCDirector::willSwitchToScene`, i.e. in the middle of the loading screen -> menu transition, and allocating fonts and sprites there is what kills ios. the overlay is now built on the next main thread tick, against whichever scene is running by then.
- [fix] the stage strip no longer dereferences a label that failed to create, and it is bounds checked against the stage label array.
- [fix] the version check no longer runs inside `$on_mod(Loaded)`; it fires once the menu layer is up. `setMouseEnabled` is desktop only now.
- added startup breadcrumbs to the geode log (`load start`, `load complete`, `building overlay`, `overlay attached`, `menu ready`) so a crash on a platform we cannot debug locally can be pinned to a stage.
- added `tools/check-ios-linkage.py`, which checks a packaged `.geode`'s ios slice against a geode ios release.
- [build] the combined package is forced back to deflate. the `combine` action started defaulting to `--zstd` and the geode ios loader has no zstd, so the package extracted to nothing and the game said "no binary could be found for current platform". the action is pinned and a check step now fails the build if a package is not deflate.
- you can drag the pause menu af button anywhere on mobile now, and the button glow follows the logo instead of drawing a circle around it.

# v2.4.1

- **mobile pause menu button**: android and ios now get an AF button in the pause menu, directly under the settings button and the same size as it. tap it to open the control panel.
- the floating draggable af button is now off by default on mobile; turn it back on with the new "floating af button" setting.
- keybind and terminal settings are now windows/mac only.
- [build] workflow now builds android32, android64 and ios, and still packages one combined `.geode` if ios fails.

# v2.4.0

- **auto-update in game**: the out-of-date popup now downloads, verifies and installs the new `.geode` itself, then restarts the game. no more browser round-trip.
- the update download shows a live progress panel with percentage, MB downloaded / MB total and current speed in MB/s.
- downloads always resolve `releases/latest/download/afterflow.prsevend.geode`, so the updater no longer depends on the release tag naming scheme.
- update installs use a safe write (temp file + rename), so an interrupted download can no longer leave a corrupt `.geode` behind.
- added a 120s transfer timeout to the update download so a dead connection cannot strand the progress panel.
- **config import / export**: the settings tab can copy the current gameplay tuning to the clipboard as JSON and paste it back, with clamping and a status readout.
- **game mode icons**: the settings tab shows the cube, ship, ball, ufo, wave, robot, spider and swing icons in your own colours, centred in their own row with a rounded backdrop. the icon for the mode you are currently in is highlighted, the rest dim.
- [fix] game mode icons no longer render inside the theme colour swatches.
- [fix] the newest log line is marked with a full-width accent row instead of a 3px vertical bar that looked like a text cursor.
- [fix] panel glow reduced from 7 rings at 8 alpha to 5 rings at 3 alpha, and the drop shadow softened from 120 to 72 alpha.
- [fix] panel shell is no longer crushed to near-black: the tint multipliers moved from `0.62/0.70` to `0.88/0.92`.
- [fix] smoother rounded corners everywhere (`SEGMENTS` 10 -> 24).
- [fix] `CMakeLists.txt` version was stuck at `2.3.0` while `mod.json` and `version.txt` said `2.4.0`.
- [build] a post-build step now clears geode's extracted-mod cache so a rebuild can never silently load a stale dll again. disable with `-DAFTERFLOW_PURGE_UNZIPPED=OFF`.

# v2.29

- redesigned the in-game panel: compact header, stage pills, all-mode/wave stat readouts, striped live log, translucent cards and softer pill buttons.
- new **ui customization** settings: primary color, secondary color, panel scale and font scale. changes apply live while the panel is open.
- [fix] windows builds with clang-cl and ninja again; msvc-only flags and apple architectures are no longer applied to every platform.
- [fix] the packaged `.geode` now includes the bundled fonts and their license.

# v2.2.0

- new custom in-game control panel on **f9** with stage arrows, stage dots, a live log, copy log, close and a terminal shortcut.
- the panel pauses the game while open and resumes when it is closed.
- added android and ios targets. mobile gets a draggable **af** button that opens the same panel, and its position is saved between sessions.
- the panel uses bundled sora fonts, with `bigFont.fnt` as a fallback.
- f9 now opens the control panel instead of the terminal directly. use the **terminal** button in the panel to open the log window.
- the live log keeps recent messages so the panel can show them and copy them to the clipboard.

# v2.1.6

- f6 now cycles stages from the windows powershell terminal and the linux kitty terminal. windows handles f6 directly in the log viewer; kitty maps f6 to a cycle helper and keeps the raw-key fallback.

# v2.1.5

- stage cycle feedback and terminal errors now go to the terminal log only. afterflow no longer shows geode notifications; open the windows powershell terminal or kitty terminal to see the selected stage.

# v2.1.4

- f6 now cycles stages outside a level too. a notification shows the selected stage while in a menu or editor.
- [fix] linux/proton terminal not opening after v2.1.2 on some compositors such as cachyos/hyprland. the watcher now finds the wayland or x11 session itself instead of depending on a process named hyprland.
- [fix] macos package now includes the native dylib, so geode no longer reports `unable to find platform binary under the name "afterflow.prsevend.dylib"`.
- linux users must update `afterflow-terminal-watch.sh` and `afterflow-terminal.service` along with the mod.

# v2.1.3

- [fix] windows terminal not showing.

# v2.1.2

macos support

# v2.1.1

- [fix] terminal runtime files are now per-user (`/tmp/afterflow-<user>`), so switching Linux accounts no longer leaves stale triggers, close files or logs that stop the terminal from opening or make kitty open and close in a loop.
- the terminal watcher ignores a trigger that existed before it started, so a stale trigger from a previous session cant reopen kitty on login
- [fix] terminal not showing up when clicked on custom set userkeybind or f9.

# v2.1.0

- f6 and f9 are now real geode keybinds instead of hard coded non-changable set configs (i realized that people with 60% kbs dont have function keys so i "fixed" this.) 
- first install comes with a tutorial that tells them how to change the keybinds for the terminal and the cycling
- the terminal toggle is no longer a hardcoded keyboard hook; it listens for the keybind setting press.

# v2.0.5

- fixed ghost predictions and death effects running while paused

# v2.0.4

- close terminal via F9 (Linux & Windows)
- [afterflow] terminal

# v2.0.3

- fix visual (dash) orbs bugging
- added 10f / 5f @ 60fps (stage 7)

# v2.0.2

- added the version check. reads `version.txt` on launch and when a level starts, at most every 10 minutes.
- if it differs from the installed version, the console and terminal say `out of date` with the release link, and the menu shows a `dismiss` / `update` popup. `update` opens your default browser.

# v2.0.1

- new purple diamond icon.
- terminal, window class and log paths renamed.
- f9 opens kitty on linux/proton or cmd on windows.
- f6 works while the terminal is focused.

# v2.0.0

- whole undetected revamp for afterflow (was previously afterglow/moonsky)

# v1.0.0

inital release