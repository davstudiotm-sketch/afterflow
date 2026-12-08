# 3.6.7

- Fix: restored the original prediction acceptance and recovery flow so the assist can find valid saves again.
- Improvement: increased the adaptive search budget progressively for every configured delay value from 0 to 380 ticks.
- Safety: capped the maximum prediction budget at 500 ms to reduce the risk of long game stalls.

# 3.6.2

- Fix: delay candidates are now generated consecutively from 1 through the selected limit, up to 380 ticks, instead of skipping values in large windows
- Fix: removed the repeated-collision early-stop rule, so it no longer abandons the search for that reason
- Performance: increased the search budget for larger delay windows; the search can still stop if its time budget is exhausted
- Interface: softened the control panel and card corners with larger rounded radii
