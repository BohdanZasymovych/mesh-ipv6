# Project: IPv6 Mesh (Thread)

Computer networks course project: build and study an IPv6 mesh using Thread (OpenThread over IEEE 802.15.4) as the example protocol, on nRF52840 boards. See [README.md](../README.md) for the repository layout, build/flash commands and per-app docs; do not duplicate that here.

## Goals

- **SED sensor node** (`ot-sed`): Sleepy End Device that sends sensor data.
- **SSED display node** (`ot-ssed`): Synchronized Sleepy End Device (CSL) that displays the sensor data.
- **Router with a Thread service**: stores the sensor data and shares it with the SSED node.
- **Sniffer/monitor node** (`ot-node` + `monitor/`): a separate node that builds the network topology.
- **IKEA GRILLPLATS socket**: controlled over Matter from a node in the network (laptop Border Router, see `docs/border-router.md`).
- **Experiments**: test the network and general Thread/mesh capabilities (see `docs/testing.md`).

## Hardware

- 5 × nRF52840 modules (nice!nano)
- 2 × ESP32-C6-WROOM-1-1U (MCN8)
- 1 × IKEA GRILLPLATS smart socket with Matter support

### nRF52840 board details

Taken from `INFO_UF2.TXT` on one board; assumed to apply to all 5 unless checked.

- Model: nice!nano
- Board ID: nRF52840-nicenano
- Bootloader: UF2 Bootloader 0.6.0 (flashes `.uf2` files over USB)
- SoftDevice: S140 v6.1.1
- Bootloader date: Jun 19 2021

## Rules

- Keep everything simple; do not overcomplicate things.
- Think about architecture and how to organize code and files clearly and in a standard way, but without overcomplication.
- Put code shared between firmware apps in `common/`; do not copy it between apps.
- For all math and formulas, in answers and in Markdown files, use LaTeX instead of Unicode symbols.
- Sources in docs: end every doc that cites references with a `## **Sources**` section. Each source is one bullet: `- [Title](URL), Publisher: what to read there` (the detail after the colon is optional). Use the full document title; RFCs are written `RFC NNNN: Title`, published by `IETF`. Every source must have a link. Inline citations link the short name, e.g. `[RFC 5952](URL)`.
- Headings in docs are bold, at every level, including the `#` title: `## **Heading**`. Headings inside code blocks are not headings and stay as they are.
- Nested lists in Markdown files are indented by four spaces per level, not two or three: MkDocs (Python-Markdown) does not render shorter indents as nested.
