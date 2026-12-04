# The status API

What the [status page](../README.md#status-page) shows, as JSON, for a script or a dashboard.
It needs no sign-in and changes nothing on the device. What was used over time is in the
[history API](history-api.md).

Ask for it at `piepr.local`, `piepr` or the IP address (a second Piepr on the network
is `piepr-2.local`). Under any other name, such as
one your router made up (`piepr.lan`), the answer is `403`: that keeps a website from
reading your meter through your browser.

```bash
curl http://piepr.local/api/status
```
```json
{"firmware":"1.4.0","board":"ESP32-C3 SuperMini","uptime_s":86400,
 "wifi":{"rssi":-61},
 "readers":{"connected":2,"max":5},
 "telegrams":{"ok":86000,"crc_errors":2,"overflows":0,"truncated":0,"uart_errors":0,
              "last_ok_ms":640,"last_rejected_ms":3600000},
 "meter":{"name":"ISK5\\2M550T-1013","dsmr_version":50,"time":"2026-11-28T15:33:42+01:00",
  "tariff":2,"delivered_t1_wh":4821377,"delivered_t2_wh":3907142,
  "returned_t1_wh":0,"returned_t2_wh":0,"power_delivered_w":412,"power_returned_w":0,
  "phases":[{"delivered_w":301,"returned_w":0,"voltage_dv":2314,"current_ma":1000},
            {"delivered_w":68,"returned_w":0,"voltage_dv":2298,"current_ma":0},
            {"delivered_w":43,"returned_w":0,"voltage_dv":2331,"current_ma":0}],
  "gas_l":2218934,"gas_time":"2026-11-28T15:30:00+01:00"}}
```
Whole numbers in the smallest unit: Wh, W, tenths of a volt (`_dv`), mA, litres. The
counts are since start-up; `last_ok_ms` is how long ago the last valid telegram
arrived and `last_rejected_ms` how long ago one failed its checksum (`crc_errors`), was
too long (`overflows`) or was cut off by the next one (`truncated`). A
value that isn't known is left out: `rssi` without WiFi, `last_ok_ms` and everything in
`meter` until a telegram arrived, `last_rejected_ms` while none was rejected, and
whatever the meter doesn't send. The objects themselves, and three `phases`, are always
there.
