# RAK 1W (RAK3401 + RAK13302) reliability mods

This repo is [MeshCore](https://github.com/meshcore-dev/MeshCore) with extra
changes for RAK 1 watt solar nodes. Everything else is stock MeshCore.

## Mod 1: Low-voltage cutoff with resume hysteresis

**Problem:** Stock firmware has no low-voltage protection on the RAK3401
(`NRF52_POWER_MANAGEMENT` isn't enabled for it, and MeshCore has no runtime
cutoff on any nRF52 board). When the battery sags to ~3.4-3.6 V, 1 W transmit
pulses brown the node out, it reboots on the rebounded voltage, transmits,
and browns out again - the node flickers and the battery never recovers.

**Fix:**

| State | Rule |
|---|---|
| Running | Battery checked every 60 s. Below **3.4 V** for 3 checks in a row -> hibernate |
| Hibernating | Radio, PA, 5 V boost and 3V3_S rail off, MCU asleep. Re-checks every 5 min. Reboots at **3.8 V** or when USB is plugged in |
| Cold boot | Won't start below **3.6 V** (USB power skips this) |

After a recovery, `get pwrmgt.bootreason` shows `Shutdown: Low Voltage`.

Thresholds live in `variants/rak3401/variant.h`, or override them in
`variants/rak3401/platformio.ini` build flags:

```
-D PWRMGT_VOLTAGE_CUTOFF=3400
-D PWRMGT_VOLTAGE_RESUME=3800
-D PWRMGT_VOLTAGE_BOOTLOCK=3600
-D PWRMGT_CHECK_INTERVAL_SECS=60
-D PWRMGT_CUTOFF_CONSECUTIVE=3
-D PWRMGT_HIBERNATE_CHECK_SECS=300
```

Why not SYSTEMOFF + LPCOMP wake (MeshCore's built-in approach)? LPCOMP only
offers coarse VDD-ratio steps (~3.57 / 3.92 / 4.28 V here) that depend on
divider tolerance. Too high and the node never wakes. Polling the ADC gives
exact thresholds that match the telemetry voltage and can't get stuck off.

### Bench test before deploying

Bench supply on the battery connector, **USB unplugged**, build with
`-D MESH_DEBUG=1 -D PWRMGT_HIBERNATE_CHECK_SECS=30`:

1. ~3.3 V -> shuts down within ~3 min
2. 3.7 V -> stays off
3. ~3.85 V -> reboots (allow up to the 30 s check interval)

Thresholds compare against the node's stock battery reading (no calibration
needed). On the bench that reading tracked the supply closely around
3.4-3.8 V and read ~0.15 V low near 4.35 V, so the cutoff/resume points were
picked in the range where the stock reading is accurate.

## Mod 2: Voice repeater (T-Deck Connect Lite push-to-talk)

**Problem:** T-Deck Connect Lite sends push-to-talk voice in its Team mode as raw
zero-hop packets. Stock repeaters drop those, so only the handhelds could pass voice on.

**Fix (examples/simple_repeater/VoiceRelay.*):**

- Passes on voice notices (`0x50`) and wrapped voice packets / requests (`0x52`) once each, with the
  hop count (ttl) lowered by one, after a short random wait (50-350 ms, a bit sooner than handhelds).
  Nothing with ttl 0 is passed on. The audio stays sealed with the group key: no password needed.
- Keeps the last 3 clips (up to 40 pieces each) and answers "missing pieces" requests from them.
- Standard mode is a stock repeater: the official app, remote login, CLI and adverts work as before.

**Team mode (admin CLI, also from the T-Deck Connect Lite app's repeater menu):**

| Command | What it does |
|---|---|
| `voice` | which mode it is in (and how long it has been quiet) |
| `voice team` | Team mode: 916.5 MHz / 500 kHz / SF10 / CR5, in 2 s (the answer goes out first) |
| `voice team 11` | Team mode with another SF (9, 10 or 11: must match the units' developer setting) |
| `voice sf <9-11>` | change Team mode's SF (applied now if in Team mode) |
| `voice off` | back to its saved radio settings (`set radio`), US/Canada on a new board |
| `voice idle <min>` | back to the mesh after this long with nothing heard (default 60, 0 = never) |
| `voice stats` | voice packets heard / passed on / answered from the clip cache |

The saved radio settings are never changed by a voice mode. A voice mode survives a power cut
(restored 5 s after boot) and always falls back to the mesh after the idle time.
`ver` shows `v1.18.0-voice2`.

Host test: `g++ -std=c++17 -I examples/simple_repeater test/voice/voice_relay_test.cpp examples/simple_repeater/VoiceRelay.cpp && ./a.out`

## Building

```bash
pip install platformio
pio run -e RAK_3401_repeater
```

Output is in `.pio/build/RAK_3401_repeater/` (`firmware.zip` for BLE OTA,
`firmware.hex` for USB). For a UF2: `pio run -e RAK_3401_repeater -t create_uf2`.
Other targets: `RAK_3401_room_server`, `RAK_3401_companion_radio_ble`,
`RAK_3401_sensor`.

## Pulling in new MeshCore releases

```bash
git remote add upstream https://github.com/meshcore-dev/MeshCore.git   # once
git fetch upstream
git merge upstream/main
```

The mods only touch `variants/rak3401/` and this file, so merges are usually
clean.
