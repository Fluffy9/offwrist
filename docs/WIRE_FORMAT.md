# QB1 wire format

One frame per line, UTF-8, terminated by `\n`. The same lines go to the gateway over TCP and into recordings, so a recording can be replayed into the gateway exactly as it would have arrived live.

```
QB1,<session>,<seq>,<epoch_ms>,<kind>,<a>,<b>,<c>,<hmac>
```

| Field | Meaning |
|---|---|
| `QB1` | Format version |
| `session` | Random 8 hex characters, new each time streaming starts |
| `seq` | Starts at 1 each session, +1 per frame |
| `epoch_ms` | Phone clock, milliseconds. **Informational only. The gateway must use its own clock for staleness and alarms.** |
| `kind` | `RT` reading, `LK` band link event |
| `a`,`b`,`c` | See below. `-` means absent. |
| `hmac` | Lowercase hex HMAC-SHA256 over every byte of the line before the final comma, keyed with the shared key (UTF-8 bytes) |

Fields never contain commas or newlines. Anything outside `A-Z a-z 0-9 . - _ +` is replaced with `_`, and fields are cut at 24 characters.

## Kinds

`RT` (reading, about once a second while the band is streaming)
- `a` heart rate in bpm. `0` means the band reported zero, `-1` means it reported nothing parseable.
- `b` step count, `-1` if absent.
- `c` temperature as sent by the band, `-` if absent.

`LK` (link)
- `a` `1` = the app now has a notification link to the band, `0` = the link dropped.
- `b` `0`, `c` `-` (unused).

## What the gateway should do

1. Split on `,`; require exactly 9 fields and `QB1`.
2. Recompute the HMAC over the payload (everything before the last comma) and compare in constant time. Drop on mismatch.
3. Within one `session`, drop any frame whose `seq` is not greater than the last accepted one.
4. Treat missing frames as missing, not as zero. Run the signal-loss timer on the gateway's own clock.

`tools/gateway_stub.py` is a readable reference of exactly this.

## Known limits (v1)

- Integrity and authenticity only. **The data is not encrypted**; anyone on the same network can read the readings. Do not describe v1 as confidential.
- A recorded session can be replayed into a new connection by someone who captured it, because the gateway does not issue a challenge. A session id the gateway has already seen should be refused.
- The shared key is typed into the phone and stored in the app's private storage, not in hardware-backed storage.
