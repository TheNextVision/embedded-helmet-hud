# UART protocol (draft)

**Status: draft – not implemented.** This document records requirements and open
decisions so the firmware of both controllers grows in the same direction from the start.
It deliberately does **not** fix a final byte layout yet.

## Constraints

* Three wires through the mask hinge: TX, RX, GND (3.3 V level, common ground).
* Only control commands, states and measurements – **no image data**. The HUD renders
  locally.
* Both sides must detect a lost link and enter a defined state (heartbeat).
* The protocol belongs in a shared library under `lib/` so the mask and main controllers
  use the same definitions.

## Requirements

1. **Framing** – the receiver resynchronises even after a lost byte (start
   pattern/sync).
2. **Integrity** – checksum (e.g. CRC-8 or Fletcher-16); discarded frames are counted.
3. **Versioning** – a version field so both firmwares can be updated independently.
4. **Heartbeat** – periodic liveness signals from both sides; after N missing heartbeats
   the link is considered lost.
5. **Idempotency** – a repeated command must not trigger a second motion sequence
   (sequence number or target state instead of "toggle").
6. **No blocking** – sending and receiving are non-blocking, with timeouts.

## Proposed frame (discussion basis)

| Field | Size | Note |
| --- | --- | --- |
| Sync | 2 B | fixed start pattern, e.g. `0xA5 0x5A` |
| Version | 1 B | protocol version |
| Type | 1 B | `CMD`, `STATE`, `TELEMETRY`, `HEARTBEAT`, `ACK` |
| Sequence | 1 B | increments per sender, used for ACK and duplicate detection |
| Length | 1 B | payload length |
| Payload | 0…n B | type-specific |
| CRC | 2 B | over version…payload |

All multi-byte values little-endian. Keep the maximum payload small enough for a frame
to fit into a UART buffer (guideline ≤ 32 B).

## Messages (conceptual, no IDs yet)

* **Faceplate**: open, close, stop, state (open/closed/moving/error), limit switches.
* **Backplate**: open, close, state.
* **HUD**: switch mode, brightness, displayed values (left/right distance, battery level,
  warnings).
* **Eyes**: colour/brightness/effect (unless that control stays local anyway).
* **System**: heartbeat, error code, shutdown announcement.

## Open decisions

* Baud rate (115200 Bd is the obvious starting point, higher if needed).
* Binary or text-based (binary is more compact and robust, text is easier to debug).
* Whether ACKs are needed or state reports are sufficient confirmation.
* Who is master: the main controller runs the logic, the mask controller reports states –
  the direction of individual messages follows from that.
* Error behaviour on link loss: HUD warning? Hold the faceplate in the last safe position?

## Out of scope for this draft

* Firmware updates over the link (OTA/flashing).
* Audio streaming.
* Time distribution between the controllers.
