# L.E.G.I.O.N.
**Linked Expandable Grid of Informative Orchestrated Nodes**

A decentralized, battery-powered IoT sensor network built on the **CHIRP** (Communication for Heterogeneous IoTs with Round-Robin Protection) algorithm. Each node, a **LEGIONNAIRE**, senses its environment, monitors its own power, logs telemetry locally, and exchanges data directly with its peers over a custom Sub-1 GHz link. There is no coordinator, gateway, or base station.

UCF Senior Design, Group 14. 

**Sponsor: DRACO Lab (Dr. Mike Borowczak).**

---

> **New to the repository or GitHub?** Start with **CONTRIBUTING.md** for setup instructions, development workflow, and contribution guidelines.

---

## Table of Contents
1. [Project Overview](#project-overview)
2. [System Architecture](#system-architecture)
3. [Repository Structure](#repository-structure)
4. [Team and Ownership](#team-and-ownership)
5. [Getting Started](#getting-started)
6. [Build Configuration](#build-configuration)
7. [Git Workflow](#git-workflow)
8. [Project Status](#project-status)
9. [Specifications](#specifications)
10. [References](#references)

---

## Project Overview

LEGION extends the 2026 CHIRP implementation on ESP32/ESP-NOW (VanWormer, *CHIRPI*) to a low-power, long-range platform: a custom PCB built around the TI **CC1354P10** using a proprietary **915 MHz, 2-GFSK, ~50 kbps** link.

Each LEGIONNAIRE provides:

- **CHIRP** round-robin peer-to-peer scheduling with firefly-inspired phase synchronization
- **Temperature and humidity** sensing (HDC2080)
- **Power monitoring** (INA226) for node health and energy characterization
- **External SPI NOR flash** (BY25Q64ES) with a circular FIFO telemetry log
- **UART over USB-C** for a terminal monitor and the operator GUI
- **Status LEDs**: red = unsynchronized, blue = attempting to sync, green = synchronized

**Initial goal:** a working network of at least 3 nodes that can add, lose, and rejoin nodes while continuing to operate.

## System Architecture

```
 +---------------------------- LEGIONNAIRE -----------------------------+
 |  Sensors (I2C)      Flash Logger (SPI)      Control UART (USB-C)     |
 |  HDC2080, INA226    BY25Q64ES FIFO          Operator GUI / terminal  |
 |        \                 |                        /                  |
 |         +--------- FreeRTOS tasks + IPC (queues, mutexes) ---------+  |
 |                          |                                           |
 |                CHIRP (pairing, sync, peer table)                     |
 |                          |                                           |
 |           RF Link (TI RF Driver, proprietary Sub-1 GHz)              |
 |                          |                                           |
 |        CC1354P10: Cortex-M33 (app) + Cortex-M0 (RF core)            |
 +----------------------------------------------------------------------+
```

**Simplified OSI mapping**

| Layer       | LEGION                                              |
|-------------|-----------------------------------------------------|
| Application | CHIRP algorithm + sensor payload                    |
| Network     | CHIRP P2P interactions (round-robin, node-ID addressing) |
| Link        | Proprietary RF MAC (framing, CRC, timing)           |
| Physical    | CC1354P10 radio (915 MHz 2-GFSK; 2.4 GHz optional)  |

**FreeRTOS task priorities**

| Task                 | Priority |
|----------------------|----------|
| CHIRP Synchronization| 6        |
| CHIRP Radio          | 5        |
| Control UART         | 4        |
| Flash Logger         | 3        |
| Sensor Acquisition   | 2        |
| Broadcast Listening  | 1        |
| Idle (tickless)      | 0        |

Full design details live in [`docs/`](docs/).

---

## Repository Structure

```
legion/
├── README.md
├── CODEOWNERS
├── .gitignore
├── .gitattributes
│
├── docs/
│   ├── reports/                 # SD1 / SD2 reports (PDF + source)
│   ├── design/                  # architecture notes, diagrams, protocol/packet specs
│   ├── test-plans/              # test procedures and recorded results
│   └── references/              # links/notes on datasheets, VanWormer thesis, etc.
│
├── firmware/
│   ├── legionnaire/             # main CC1354P10 firmware (CCS + SysConfig project)
│   │   ├── app/                 # main/init, task creation, FreeRTOS config
│   │   ├── chirp/               # pairing math, phase coupling, peer manager, round task
│   │   ├── rf/                  # RF link layer, TI RF driver wrapper, packet framing
│   │   ├── drivers/             # ina226, hdc2080, spi_flash (I2C/SPI drivers)
│   │   ├── storage/             # flash logger, circular FIFO
│   │   ├── ui/                  # status LEDs, UART command parser, authentication
│   │   ├── common/              # telemetry record (16 B), shared types, config
│   │   └── legionnaire.syscfg
│   ├── prototypes/              # LaunchPad bring-up experiments (I2C, RF TX/RX, standby current)
│   └── esp32-reference/         # initial CHIRP study on ESP32 (reference only)
│
├── hardware/
│   ├── kicad/                   # schematics, PCB layout, project libraries
│   ├── bom/                     # bill of materials (CSV) + sourcing notes
│   ├── fabrication/             # Gerbers / release packages, tagged per revision
│   └── bench-tests/             # reverse-polarity, regulator, power-monitor test notes
│
├── tools/
│   └── operator-gui/            # desktop GUI (UART client) + terminal monitor scripts
│
└── scripts/                     # helper scripts (e.g. flash multiple nodes, log parsing)
│
│
└── website/                     # Files used for the LEGION.html website
```

**Rules of thumb**

- One top-level folder per *kind* of artifact (`firmware`, `hardware`, `tools`, `docs`). Subsystem ownership is handled by `CODEOWNERS` and branch prefixes, not by splitting the repo per person.
- Prototype and LaunchPad experiments go in `firmware/prototypes/` so `firmware/legionnaire/` stays clean and buildable.
- Every folder with real content gets its own short `README.md` explaining what it is and how to build or use it.

---

## Team and Ownership

| Member              | Role                      | Primary areas                                          |
|---------------------|---------------------------|--------------------------------------------------------|
| Christian Pumarada  | Embedded Manager          | MCU architecture, firmware, FreeRTOS, CHIRP integration|
| Tiago Lima          | RF Subsystem Manager      | RF link/driver, SmartRF config, antenna and RF circuit |
| Kirulos Yousef      | Power Subsystem Manager   | Battery, regulator, protection, power-monitor hardware |
| AJ Abusharkh        | Interface/Sensor Manager  | Sensor integration, I/O interfaces                     |

Shared areas (HAL, sensor drivers, system services, CHIRP/network management) require coordination across the team. See `CODEOWNERS` for review assignments.

---

## Getting Started

### Prerequisites

| Tool                                   | Purpose                                  |
|----------------------------------------|------------------------------------------|
| Code Composer Studio (CCS) + SysConfig | Build, flash, debug firmware             |
| SimpleLink Low Power F2 SDK (CC13xx)   | TI drivers, RF driver, FreeRTOS support  |
| SmartRF Studio                         | PHY configuration and RF testing         |
| KiCad                                  | Schematic and PCB design                 |
| Git                                    | Version control                          |

> Record the exact **CCS and SDK versions** the team standardizes on here: `CCS: TBD`, `SimpleLink SDK: TBD`. Mismatched SDK versions are the most common cause of "works on my machine."

### Clone and build

```bash
git clone <repo-url> legion
cd legion
```

1. Open CCS and import `firmware/legionnaire/` (Project, Import CCS Projects).
2. Confirm the SDK path matches the version listed above.
3. Set the node ID and network size (see below), then build and flash.

---

## Build Configuration

Following the CHIRP reference implementation, each node gets its identity at build time so the same source runs on every board:

| Setting      | Meaning                                     | Notes                                   |
|--------------|---------------------------------------------|-----------------------------------------|
| `CHIRP_ID`   | Unique node index in `[0, M-1]`             | One per physical node                   |
| `MAX_PEERS` (M) | Maximum network size / cycle length      | Currently planned as **4**              |

> The operator password for the UART interface is a build-time secret. **Never commit it.** Keep it in a git-ignored file (e.g. `firmware/legionnaire/common/secrets.h`) and commit a `secrets.h.example` template instead.

---

## Git Workflow

- **`main`** is protected: always builds, always demo-able. No direct pushes; merge via Pull Request with at least one review.
- Work happens on short-lived branches cut from `main`, named `<area>/<short-description>`:

  | Prefix   | Use                         | Example                        |
  |----------|-----------------------------|--------------------------------|
  | `fw/`    | firmware (app, CHIRP, tasks)| `fw/flash-logger-fifo`         |
  | `rf/`    | RF link and driver          | `rf/packet-framing`            |
  | `hw/`    | schematics, PCB, BOM        | `hw/power-subsystem-layout`    |
  | `gui/`   | operator GUI / tools        | `gui/node-status-panel`        |
  | `docs/`  | documentation               | `docs/sd2-test-plan`           |
  | `fix/`   | bug fixes                   | `fix/ina226-calibration-reset` |

- **Commit messages:** short imperative summary, prefixed with the area, e.g. `fw: add INA226 driver with calibration restore`.
- **Pull Requests:** describe what changed, how it was tested (LaunchPad, bench, PCB), and link the related issue. Keep PRs small and focused.
- **Issues and milestones:** track work as GitHub Issues, grouped by milestone (`SD1`, `SD2`) and labeled by area (`firmware`, `rf`, `hardware`, `gui`, `docs`, `bug`).
- **Hardware revisions:** tag PCB releases (`pcb-rev-A`, `pcb-rev-B`) and store the matching fabrication package under `hardware/fabrication/`.
- **Binary files:** do not commit build output (`Debug/`, `Release/`, `*.out`). Large datasheets and PDFs should be linked from `docs/references/` or stored with Git LFS.

---

## Project Status

| Area                         | Status                                                        |
|------------------------------|---------------------------------------------------------------|
| Research and component selection | Complete (SD1 report)                                     |
| Reverse-polarity protection  | Demonstrated on bench                                         |
| INA226 voltage readings      | Demonstrated with software correction; root cause of scale error still to be verified on custom PCB |
| LaunchPad RF TX/RX           | Text transmitted between two LaunchPads                       |
| MCU standby current          | Reduction observed (active vs. standby)                       |
| CHIRP on CC1354P10           | In progress                                                   |
| Sensors, flash logging, GUI  | Planned / in progress                                         |
| Custom PCB                   | Layout in progress; fabrication planned for SD2               |

*Update this table as milestones are reached so it stays honest.*

---

## Specifications

| Parameter            | Target                    |
|----------------------|---------------------------|
| Network size         | At least 3 nodes          |
| Range                | Up to 25 m                |
| Packet delivery ratio| 80% or better             |
| Packet latency       | Up to 500 ms              |
| Network sync latency | Under 3 minutes           |
| Interface latency    | Up to 5 s                 |
| Battery life (full load) | At least 30 minutes   |
| Budget               | $1,500 total; target under $100 per node |

---

## References

- M. Borowczak and G. Purdy, "S-CHIRP: Secure communication for heterogeneous IoTs with round-robin protection," IEEE ICCE, 2018.
- C. VanWormer, *CHIRPI: Implementing and Analyzing the CHIRP Communication Algorithm on ESP32 Hardware*, UCF, 2026.
- Texas Instruments: CC1354P10 datasheet and technical reference manual, LP-EM-CC1354P10 design files, INA226 and HDC2080 datasheets.

## License

TBD (confirm with the project sponsor before making the repository public).
