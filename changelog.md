# 3.6.6

- Fix: a delay candidate is only accepted after surviving the complete prediction horizon; the previous 12-tick early-acceptance window is removed
- Fix: wave, ship, spider and UFO recovery simulations now verify the full prediction horizon before marking a delayed input as safe
- Change: the adaptive search budget scales across every delay value from 0 to 380, reaching up to 1,200 ms at 380 ticks
- Change: the search still checks integer delay candidates in order, from 1 through the selected limit; tick 0 remains the immediate-input baseline
- Safety: the search retains a hard time limit, so very large searches can still stop when the budget is exhausted

# 3.6.2

- Fix: delay candidates are now generated consecutively from 1 through the selected limit, up to 380 ticks, instead of skipping values in large windows
- Fix: removed the repeated-collision early-stop rule, so it no longer abandons the search for that reason
- Performance: increased the search budget for larger delay windows; the search can still stop if its time budget is exhausted
- Interface: softened the control panel and card corners with larger rounded radii
