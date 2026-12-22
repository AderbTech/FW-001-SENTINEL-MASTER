# FW-001 SENTINEL-MASTER

Zephyr RTOS **COMBUS master** bench-test firmware for the Guition **JC-ESP32P4-M3-DEV**
(ESP32-P4 dual-core RISC-V + ESP32-C6 coprocessor, 32 MB PSRAM, 16 MB Flash).

Implements **SEN-PRO-001 Rev 0.9** (unencrypted bus, serial-number addressing, enrolled-only
polling) with a portable C11 codec that also builds and tests on the host.

| Item | Value |
|---|---|
| Target board | `jc_esp32p4_m3_dev/esp32p4/hpcore` |
| Bus | RS-485 COMBUS, **38400 8N1**, reply timeout **15 ms** |
| Console | USB Serial/JTAG Zephyr Shell |
| Specs | SEN-DKS-001, SEN-FW-001/002, SEN-PRO-001/002/004 |

> Rev 0.9 decisions win over older DIP / seal wording: **no DIP switches**, **no COMBUS seal**
> (`DEC-61`, `DEC-68`–`DEC-73`, `DEC-123`).

---

## Repository layout

```
├── boards/aderbtech/jc_esp32p4_m3_dev/   # Out-of-tree board (pins / DTS only)
├── boards/esp32p4_function_ev_board.overlay
├── lib/combus/                         # Portable C11 codec + master core
├── src/                                # RS-485, poll loop, sim nodes, shell CLI
├── tests/                              # Host CTest unit tests
├── west.yml
├── prj.conf
└── .github/workflows/build-zephyr.yml
```

Hardware pins live **only** in board DTS / overlays. Core protocol code under `lib/combus/`
includes **zero** Zephyr headers so the same sources run on PC and on the P4.

---

## JC-ESP32P4-M3-DEV pinout (COMBUS bench)

| Function | GPIO | Notes |
|---|---|---|
| COMBUS UART1 TX | **26** | On-board MAX485 |
| COMBUS UART1 RX | **27** | On-board MAX485 |
| COMBUS DE/RE | **2** (JP1) | *Optional software DE* for an external transceiver. On-board MAX485 already auto-generates DE/RE in hardware (74LVC1G132 one-shot) — no direction GPIO on the bus connector. |
| Heartbeat LED | **1** (JP1) | Board has **no** user LED; wire an external LED + resistor to JP1 GPIO1, or ignore. |
| USB console | USB-Serial/JTAG | Native USB-C (`303A:1001`). Prefer this port for the Zephyr shell. |
| Alt. UART0 console | 37 TX / 38 RX | CH340C USB-C bridge (optional). |
| BOOT button | 35 | Active low (also ETH RMII TXD1 — fine if Ethernet unused). |

**Remap pins:** edit `boards/aderbtech/jc_esp32p4_m3_dev/jc_esp32p4_m3_dev_hpcore.dts`
and `*-pinctrl.dtsi`, or drop an `app.overlay`. Migrating to ESP32-S31 / SH001 is a **new
board overlay only** — do not put GPIO numbers in `src/` or `lib/combus/`.

RS-485 connector (MX1.25 4-pin): A/B per Guition silk; pair with a USB–RS-485 dongle or
loopback TX↔RX for `combus loopback`.

---

## Host unit tests (no Zephyr)

```bash
cmake -S tests -B tests/build -DCMAKE_BUILD_TYPE=Debug
cmake --build tests/build
ctest --test-dir tests/build --output-on-failure
```

Coverage: CRC-16/CCITT-FALSE (SEN-PRO-001 vectors), 24-byte payload, stream resync on
`A5 58`, Address **3** discovery helpers, address allocation from **10**, enrolled-only
poll cursor, NACK parsing.

---

## Zephyr: init / build / flash

Requires [West](https://docs.zephyrproject.org/latest/develop/west/index.html) and
[Zephyr SDK ≥ 1.0](https://docs.zephyrproject.org/latest/develop/toolchains/zephyr_sdk.html)
(RISC-V toolchain). ESP32-P4 support needs Zephyr **≥ 4.4** / `main`. Also:
`pip install west ninja 'esptool>=5.0.2'`.

```bash
# Recommended: Zephyr as the west manifest, this app as -s source
mkdir -p ~/zephyrproject && cd ~/zephyrproject
west init --mr main
west update hal_espressif cmsis cmsis_6 mbedtls mcuboot zcbor segger
west zephyr-export
export ZEPHYR_BASE=$PWD/zephyr

# Preferred Guition board target (BOARD_ROOT = this repo)
west build -b jc_esp32p4_m3_dev/esp32p4/hpcore -s /path/to/FW-001-SENTINEL-MASTER -p always -- \
  -DBOARD_ROOT=/path/to/FW-001-SENTINEL-MASTER

# Flash (USB-Serial/JTAG). If the chip stays in download mode:
west flash
# or: west flash --reset-type watchdog-reset
```

Alternatively, from this repo: `west init -l .` then `west update` (uses `west.yml`).

**Fallback** (stock Espressif Function-EV board definition + Guition pin overlay):

```bash
west build -b esp32p4_function_ev_board/esp32p4/hpcore -s /path/to/FW-001-SENTINEL-MASTER -p always -- \
  -DBOARD_ROOT=/path/to/FW-001-SENTINEL-MASTER \
  -DEXTRA_DTC_OVERLAY_FILE=/path/to/FW-001-SENTINEL-MASTER/boards/esp32p4_function_ev_board.overlay
```

Artifacts: `build/zephyr/zephyr.bin` / `.elf` / `.hex`.

Silicon note: many JC modules are **rev &lt; 3.0 (v1.3)** — this board locks **360 MHz** and
`SOC_ESP32P4_REV_1_3`. Rev ≥ 3.0 boards need a different Zephyr board variant (400 MHz).

---

## Bench-test walkthrough

1. Flash the firmware; open a serial terminal on the **USB-Serial/JTAG** port (any baud).
2. You should see `sentinel>` shell prompt.
3. `sentinel info` — board, SoC, firmware, uptime, bus config.
4. Enable virtual nodes (no physical slaves required):

   ```
   combus sim on
   combus discover          # IDENTIFY on reserved address 3
   combus enroll d39a9a9a9a9a9a9a9a9a9a01
   combus enroll 080808080808080808080808 10
   combus enroll 090909090909090909090909 11
   combus resume
   combus nodes
   combus poll 10
   combus poll_all
   combus identify 11
   combus locate 10 3
   combus status
   ```

5. With a physical RS-485 loopback (TX tied to RX, or transceiver echo):
   `combus loopback`
6. Raw frame poke: `combus raw A5580A000100xxxx` (or header-only form; CRC computed if you
   pass ADDR/CMD/LEN/DATA without sync — see `combus raw -h` / command help).

Background poll loop polls **enrolled addresses only** (`DEC-72`). Pause/resume with
`combus pause` / `combus resume`.

### Shell command summary

| Command | Purpose |
|---|---|
| `sentinel info` | Board / FW / bus / uptime |
| `combus status` | TX/RX/CRC/timeout + enrol count |
| `combus nodes` | Enrolled UID96 → addr, link, STATUS/FAULT |
| `combus discover` | Query unenrolled address **3** |
| `combus enroll <uid96_hex> [addr]` | Direct serial entry; next free ≥ **10** |
| `combus poll <addr>` / `poll_all` | One-shot POLL |
| `combus identify <addr>` | IDENTIFY |
| `combus locate <addr> [s]` | LOCATE |
| `combus loopback` | UART/RS-485 self-test |
| `combus raw <hex>` | Send frame / show reply |
| `combus sim on\|off` | Virtual SH008/SH009 + addr-3 node |
| `combus pause` / `resume` | Background enrolled poll loop |

Provisional enrolment assign over address 3 uses `SET_CONFIG` with magic offset `0xFF00`
until SEN-PRO-001 freezes the handshake bytes.

---

## CI

`.github/workflows/build-zephyr.yml` runs host CTest and a full `west build` for
`jc_esp32p4_m3_dev/esp32p4/hpcore`, uploading `zephyr.bin` / `.elf` / `.hex` artifacts.

---

## License

MIT — see [LICENSE](LICENSE).
