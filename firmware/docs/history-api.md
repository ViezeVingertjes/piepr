# The history API

What the *Usage* part of the [status page](../README.md#status-page) is made from: the
readings Piepr keeps of your meter's counters, as JSON. Like the
[status API](status-api.md) it needs no sign-in, changes nothing on the device, and is
asked for at `piepr.local`, `piepr` or the IP address (`403` under any other name).

```bash
curl "http://piepr.local/api/history?resolution=hour&rows=2"
```
```json
{"resolution":"hour",
 "columns":["time","delivered_t1_wh","delivered_t2_wh","returned_t1_wh","returned_t2_wh",
            "gas_l","gas_time","lowest_w","peak_w","new_series"],
 "rows":[["2026-12-04T14:00:00+01:00",4821377,3907142,0,0,2218934,"2026-12-04T13:00:00+01:00",null,null,false],
         ["2026-12-04T15:00:00+01:00",4821990,3907142,0,0,2219310,"2026-12-04T14:00:00+01:00",null,null,false]]}
```

| `resolution` | A row | Reaches back |
|---|---|---|
| `quarter` | the meter's counters at `time`, one every quarter-hour | 2½ to 4 days |
| `hour` | the same, one every hour | 10 to 16 days |
| `day` | the same, one every midnight | 4 to 8 months |
| `minute` | the mean power over the minute that started at `time` | the last hour |

- Usage between two rows is the difference of their counters, per tariff. The three
  resolutions are readings of the same counters: a row of 15:00 is the same in each.
  Names, units and times are those of `/api/status`: whole Wh, W and litres, the time
  as the meter's clock said it. What isn't known is `null`.
- `gas_l` was read by the gas meter at `gas_time`, which is up to an hour before
  `time` on a DSMR 4 meter.
- `lowest_w` and `peak_w` are in `day` rows only and are about the day before
  `time`'s: the lowest quarter-hour of the night (ending 00:15 to 05:00) in which nothing
  was returned, which is the house's standby, and the highest quarter-hour of the day.
  The highest `peak_w` of a month is the figure a Belgian capacity tariff goes by.
- `new_series` is `true` on the first row after a break: the first reading ever,
  another meter, or a clock or counter that went back. Don't subtract across it.
- Rows are in the order they were written, oldest first. After the meter's clock was
  set back a row can be earlier than the one before it: the later row counts.
- Piepr away for a while (no power, WiFi setup, the cable out) leaves rows out; the
  next row has the counters as they are then, so nothing is lost from the total.
- `columns` is there so that a later column doesn't break a script: look values up
  by name.
- Without `rows` the answer has everything there is, at most 381 rows (about 45 KB).
  With `rows=N` it has the newest N, or fewer when a power cut spoilt one of them. Another `resolution`, or a `rows` that isn't a
  whole number from 1 up, gets `400`.
- `minute` rows have their own columns, `time`, `power_delivered_w` and
  `power_returned_w`, are kept in memory only and start again when Piepr restarts.

```json
{"resolution":"minute",
 "columns":["time","power_delivered_w","power_returned_w"],
 "rows":[["2026-12-04T15:31:00+01:00",412,0],["2026-12-04T15:32:00+01:00",398,0]]}
```

The history is kept in a part of the flash of its own (`store` in
[`partitions.csv`](../partitions.csv)), which an update doesn't touch. Erasing the
whole flash removes it.
