# 4.0.4-beta

- Fix: the black screen when entering Geometry Dash with a resolution below 100 is gone. The lower resolution pass now only runs while you are inside a level, so the loading screen, the main menu and every other menu are always drawn normally.
- Fix: lists and scroll windows such as My Levels, saved levels, search results and the icon kit no longer draw cut, shifted or half empty. They were clipped with the wrong area because the menu was being drawn at a lower resolution.
- Change: the lower resolution pass pauses by itself while the pause menu is open, so the options window and its scroll lists look correct, and it resumes when you go back to the level.
- Change: the render target is released as soon as you leave a level, which frees memory in the menus.
- Note: the fps tab and its settings work as before. Resolution, render mode and msaa only affect gameplay now.
- Update: version number raised to 4.0.4-beta in the mod, the readme and the update check.

# 4.0.3-beta

- Fix: the game no longer freezes when you minimize it or leave the app and come back quickly with a lower resolution set. The render target and shader are rebuilt after the game was paused and the frame is only used when its framebuffer is valid.
- Fix: the glass blur capture no longer triggers a second resolution pass while it takes its snapshot.
- Fix: the pass state can no longer stay stuck if a frame is interrupted.
- Fix: game buttons such as the X of popups no longer stay enlarged without answering. The panel stops turning its touch handler off and on every time a popup opens or closes and ignores touches while a popup is visible.
- New: simple mode particles are split in three options: player particles, effect particles (portals, pads, orbs) and level particles (decoration). Each one can be turned on or off on its own.
- New: simple mode trails are split in three options: icon trail, fade trail and wave trail.
- Change: the simple mode page has ten options in three rows. All but wave and none still pick everything or clear everything in one tap. The same options are in the mod settings.
- Change: better culling now skips only the particles that are far outside the screen and applies on top of the particle options you picked.
- Tutorial and help (?): the simple mode text lists the new particle and trail options.

# 4.0.2-beta

- Interface: mini, conf and the language button moved out of the header into a row at the bottom of the side menu, under a divider. The header now only has the buffer status, help and close.
- Interface: the side menu tabs are a bit more compact so the six sections (stage, modes, spam, fps, log, settings) and the bottom row fit together.
- Fix: every panel button now shrinks its text to fit inside it, in width and in height, so labels no longer overlap at large font sizes.
- New: fps tab shows a short description of the selected render mode (blurry, pixelated, mixed) and how many pixels the game is really drawing.
- New: fps presets are now 20, 30, 40, 50, 60, 70, 80 and 100 in two rows.
- Tutorial: new steps for the bottom buttons and for the fps tab, the side menu order now includes fps, and the cursor can tap the fps tab. The tour plays once again after updating.
- Help (?): the explanation of every section was rewritten and now covers theme, safe mode, custom stages and what each fps option does.
- Credits: Dav is highlighted in red with a stronger row, the rest use neutral colors.
- Change: the red After Dav theme is applied once more on update so it is the default again. Pick any other color afterwards and it stays.
- New: simple mode in the fps tab. The fps tab now has two pages, resolution and simple mode, switched with the two buttons at the bottom. Simple mode has a master switch that reads simple mode: on or off.
- New: every simple mode option is configurable on its own, so you can enable all of them, a few, or only one: no particles, no trails, no rings, no impacts, no spawn fx, better culling and hide wave trail. All but wave and none buttons pick everything or clear everything in one tap. The same options are in the mod settings.
- New: the wave trail is kept visible in simple mode because it is very useful. It is only removed if you turn on hide wave trail.
- New: better culling. Particles that are far outside the screen are not drawn anymore, so only what you can see is rendered.
- Change: spam assist trigger cps now goes from 3 up to 50 (it was 30).
- Fix: the spam assist no longer reads an invalid time window when the trigger cps is above 31, which could make it release too early or too late.
- Performance: the fps render pass reuses its shader uniforms and texture filter instead of setting them again every frame, which saves cpu on low end phones.
- Tutorial: the fps step was rewritten and a new simple mode step explains every button. The tour also explains the new 3 to 50 trigger cps range.
- Help (?): the fps help now explains the two pages, every simple mode option, better culling and the wave trail.

# 4.0.1-beta

- New: new logo. The red part of the logo now follows the selected theme color while the white zigzag and the dark details stay untouched.
- Fix: the floating button, the control panel logo and the glow behind them now change color together with the interface theme.
- Interface: the sidebar with log, stage, settings, modes, spam and fps is wider, with taller buttons and larger labels, stacked from top to bottom on the left side.
- Interface: the header buttons (conf, mini, language, help and close) are bigger and the text fits inside them. The buffer on / buffer off status pill moved to keep a clean gap from the buttons.
- Interface: theme colors are now large 40 px targets arranged in two rows of 12 so they are easy to see and tap. The settings page below them was spaced to match.
- Change: the red After Dav theme is applied once on update, so it is the default for everyone. You can pick any other color afterwards and it stays.
- Packaging: the release archive is now named Afterdav.

# 3.7.1

- Fix: removed the stutter when respawning with the minimized panel visible. During a level the panel now draws in a light style (no glow, shadow or glass blur) and refreshes itself only when something actually changes.
- Fix: click sounds no longer go through the Geometry Dash SFX channel. Lowering or muting the game SFX volume does not affect them anymore.
- Improvement: the click sound volume is now controlled only by the "click sound volume" setting of the mod.

# 3.7.0

- New: minimized mode. A small floating panel with every stage (tight to raw and your custom stages), quick orb buffer and spam toggles, and the current timing readout.
- New: move it anywhere on the screen, resize it by dragging the corner grip or pinching with two fingers. Position and size are remembered.
- New: tap the gear inside it to change style (classic, glass, potato), theme color, size, opacity and language, or jump to the full conf window.
- New: mini button in the control panel header to minimize the panel, and a "minimized panel" setting plus opacity setting in the mod settings.
- Improvement: the minimized panel adapts to light and dark themes and to any background, with a soft shadow and border so it stays readable.
- Improvement: expanding the minimized panel opens the full control panel, and closing the full panel brings the minimized one back.

# 3.6.7

- Fix: restored the original prediction acceptance and recovery flow so the assist can find valid saves again.
- Improvement: increased the adaptive search budget progressively for every configured delay value from 0 to 380 ticks.
- Safety: capped the maximum prediction budget at 500 ms to reduce the risk of long game stalls.

# 3.6.2

- Fix: delay candidates are now generated consecutively from 1 through the selected limit, up to 380 ticks, instead of skipping values in large windows
- Fix: removed the repeated-collision early-stop rule, so it no longer abandons the search for that reason
- Performance: increased the search budget for larger delay windows; the search can still stop if its time budget is exhausted
- Interface: softened the control panel and card corners with larger rounded radii
