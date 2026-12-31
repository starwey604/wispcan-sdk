# Hardware Filters

Configure WispNative hardware acceptance filters and global non-matching policies to isolate traffic and route frames to FIFO0 or FIFO1.

## Prerequisites

Hardware filters require a WispNative adapter with IF1 control. On adapters without IF1 control, filter methods throw `WispError("No Wisp control interface")`.

## Table Layout and Types

`FilterTable` (`include/wispcan/types.hpp`) contains three members:

- `policy` (`GlobalFilterPolicy`): action for frames that match no rule.
  - `standard` (`FilterAction`): `Fifo0`, `Fifo1`, or `Reject`
  - `extended` (`FilterAction`): `Fifo0`, `Fifo1`, or `Reject`
  - `reject_standard_rtr` (`bool`): reject remote frames with 11-bit IDs
  - `reject_extended_rtr` (`bool`): reject remote frames with 29-bit IDs
- `standard` (`std::vector<FilterRule>`): up to **32** rules for 11-bit IDs (`0x000` to `0x7FF`).
- `extended` (`std::vector<FilterRule>`): up to **16** rules for 29-bit IDs (`0x00000000` to `0x1FFFFFFF`).

Each `FilterRule` has four fields:

- `mode` (`FilterMode`): `Range` (`id1 <= id <= id2`), `Dual` (`id == id1 || id == id2`), `Mask` (`(id & id2) == (id1 & id2)`), or `Disabled`.
- `action` (`FilterAction`): `Fifo0` (low-latency default `flush_us`), `Fifo1` (secondary `fifo1_flush_us`, sets `CanFrame::fifo1 = true`), or `Reject`.
- `id1`, `id2` (`uint32_t`): rule parameters. For `FilterMode::Range`, `id1 <= id2` is required.

## Full Replacement vs. Range Updates

- `set_filters(table)` validates both tables, clears existing rules, writes the new `GlobalFilterPolicy`, and uploads the standard and extended rules. Change the global filter policy while the CAN channel is stopped.
- `update_filter_range(extended, offset, rules)` reads the current global filter flags and updates only the slice `[offset, offset + rules.size())` in either the standard (`extended = false`) or extended (`extended = true`) table without clearing other rules.
- `get_filters()` reads back the active `GlobalFilterPolicy` and all hardware slots reported by the adapter (`max_std` and `max_ext`).

## Examples

### Python

```python
import wispcan as w

table = w.FilterTable()
policy = w.GlobalFilterPolicy()
policy.standard = w.FilterAction.Reject
policy.extended = w.FilterAction.Reject
policy.reject_standard_rtr = True
policy.reject_extended_rtr = True
table.policy = policy

motor_fb = w.FilterRule()
motor_fb.mode = w.FilterMode.Range
motor_fb.action = w.FilterAction.Fifo0
motor_fb.id1 = 0x180
motor_fb.id2 = 0x187
table.standard = [motor_fb]

dev.set_filters(table)

# Update slot 1 later without clearing slot 0:
diag = w.FilterRule()
diag.mode = w.FilterMode.Dual
diag.action = w.FilterAction.Fifo1
diag.id1 = 0x700
diag.id2 = 0x701
dev.update_filter_range(False, 1, [diag])
```

### C11

In C (`wispcan_c.h`), encode `gfc` bits as `ANFS[1:0] | (ANFE[3:2] << 2) | (RRFS << 4) | (RRFE << 5)` using `WISP_FILTER_FIFO0` (`0`), `WISP_FILTER_FIFO1` (`1`), and `WISP_FILTER_REJECT` (`2`):

```c
uint8_t gfc = WISP_FILTER_REJECT | (WISP_FILTER_REJECT << 2) | (1u << 4) | (1u << 5);
wisp_filter_rule_t rule = {WISP_FILTER_RANGE, WISP_FILTER_FIFO0, 0x180, 0x187};
wisp_set_filters(dev, gfc, &rule, 1, NULL, 0);
```

`update_filter_range` is available in C++ and Python only.
