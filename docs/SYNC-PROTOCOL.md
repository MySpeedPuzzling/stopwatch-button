# Sync protocol, version 1

The contract between the stopwatch and MySpeedPuzzling (MSP). **The MSP endpoint does not exist yet.** This document is
the specification for it. Until then, `make mock-server` runs a small server that implements this contract.

The code: [`SyncProtocol.cpp`](../lib/msp_core/src/msp/SyncProtocol.cpp). The request example below is also a test
fixture (`test/test_protocol`), so code and documentation cannot drift apart unnoticed.

## The idea in three sentences

The stopwatch sends finished results. It deletes a result from its outbox only after the server confirms that very
result by id. If the confirmation gets lost, the stopwatch sends the same result again, and **the server must not store
it twice**.

## Request

```
POST /api/stopwatch/v1/results
Authorization: Bearer <token>
Content-Type: application/json
```

The full URL is configured on the device (`MSP_SYNC_URL`), and so is the token (`MSP_API_TOKEN`). The token identifies
the MSP account. It travels in the header only, so that it does not end up in logged request bodies.

<!-- example-request -->
```json
{
  "protocol": 1,
  "device": { "id": "msp-a1b2c3d4e5f6", "firmware": "0.1.0" },
  "results": [
    {
      "id": "7d3f1c5e-6b0a-4c1e-9a52-0f5f2f6f9b11",
      "duration_ms": 3723456,
      "started_at": "2026-12-24T18:00:00.000Z",
      "finished_at": "2026-12-24T19:07:03.456Z",
      "pause_count": 2,
      "pauses": [
        { "at_ms": 600000, "duration_ms": 300000 },
        { "at_ms": 1200000, "duration_ms": null }
      ]
    }
  ]
}
```

| Field | Type | Meaning |
|---|---|---|
| `protocol` | integer | Always `1`. Reject versions you do not know with `400`. |
| `device.id` | string | Stable id of the device, derived from its MAC address. |
| `device.firmware` | string | Firmware version, for support. |
| `results` | array | 0 to 10 results. The device normally sends nothing when it has no results. |
| `results[].id` | UUID v4 | Created when the stopwatch is started. **The idempotency key.** |
| `results[].duration_ms` | integer | The solving time without pauses. **This is the result.** May exceed 32 bits. |
| `results[].started_at` | RFC 3339 UTC, or `null` | `null` if the device did not know the time (no Wi-Fi since power-on). |
| `results[].finished_at` | RFC 3339 UTC, or `null` | Same. If the user paused and then finished, this is when the last pause began. |
| `results[].pause_count` | integer | Number of pauses after which the user continued. |
| `results[].pauses` | array | Details of the first 32 pauses at most, so it can be shorter than `pause_count`. |
| `pauses[].at_ms` | integer | Stopwatch reading when the pause began. |
| `pauses[].duration_ms` | integer or `null` | `null` if unknown, for example because the device was switched off meanwhile. |

**Do not compute the duration from `finished_at - started_at`.** These two are only metadata. They include pauses, and
the clock may have been corrected in between. The device measures `duration_ms` with a separate clock that never jumps.

## Response

`200 OK`:

```json
{
  "accepted": ["7d3f1c5e-6b0a-4c1e-9a52-0f5f2f6f9b11"],
  "duplicates": [],
  "rejected": []
}
```

| Field | Meaning | What the device does |
|---|---|---|
| `accepted` (required) | Stored now. Send it only **after the database commit**. | Removes the result from the outbox. |
| `duplicates` | Was already stored earlier. | The same: removes it from the outbox. |
| `rejected` | List of `{"id": "...", "reason": "..."}`. The server will not store it. | Keeps it and tries again later, after the other results. |

Unknown additional fields are ignored, so the response can be extended.

| Status | Meaning | What the device does |
|---|---|---|
| `200` | See above. A body that is not valid JSON with an `accepted` list counts as an error. | – |
| `400` | Malformed request or unknown protocol version | Keeps everything, retries |
| `401`, `403` | Token missing, wrong or revoked | Keeps everything, shows "bad token", retries |
| anything else, or no answer | Server or network trouble | Keeps everything, retries |

Redirects are not followed. Retries wait 10 s, 20 s, 40 s … up to 30 minutes. "Sync now" in the menu and every newly
finished result skip the wait. The device does not start a sync while the stopwatch is running.

## The deduplication rule for MSP (Symfony)

The same result **will** arrive more than once: whenever the server stored it but the answer did not reach the device.
Two requests with the same result can even overlap.

1. The key is **the account (from the token) plus `results[].id`**. Give the table a `UNIQUE` constraint on
   `(player_id, stopwatch_result_id)`.
2. Let the database decide. Do not do "select, then insert if missing", because two overlapping requests would both find
   nothing. In PostgreSQL:

   ```sql
   INSERT INTO stopwatch_result (id, player_id, stopwatch_result_id, device_id, duration_ms, started_at, finished_at, pauses)
   VALUES (...)
   ON CONFLICT (player_id, stopwatch_result_id) DO NOTHING
   ```

   One affected row: put the id into `accepted`. Zero rows: put it into `duplicates`.
3. The first version wins. Do not overwrite a stored result with a repeated one, because the user may have edited it on
   the website in the meantime.
4. If the user deletes a result on the website, keep the id (soft delete). Otherwise a late retry would bring it back.
5. Handle every result on its own. One invalid result must not prevent the others from being stored.

A result says how long it took, not which puzzle it was. Suggested user experience: put synced times into an inbox on
the website, where the user assigns the puzzle. That part is up to MSP and not covered by this protocol.

## Try it by hand

Start the mock server in one terminal with `make mock-server`, and in another one run:

```sh
curl -s http://localhost:8080/api/stopwatch/v1/results \
  -H 'Authorization: Bearer dev-token' -H 'Content-Type: application/json' \
  -d '{"protocol":1,"device":{"id":"curl","firmware":"0"},"results":[{"id":"7d3f1c5e-6b0a-4c1e-9a52-0f5f2f6f9b11","duration_ms":61000,"started_at":null,"finished_at":null,"pause_count":0,"pauses":[]}]}'
```

The first call answers with the id in `accepted`. Run it again and the id is in `duplicates`.
