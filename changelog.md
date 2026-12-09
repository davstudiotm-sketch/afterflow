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
