# ot-rcp: Border Router radio

Firmware for the one board that serves as the radio of the Border Router: an OpenThread **Radio Co-Processor** (RCP), based on Nordic's coprocessor sample. The board runs only the 802.15.4 radio; the Thread stack runs in `otbr-agent` on the laptop and talks to the board over USB using the Spinel protocol.

Setup of the whole Border Router: [docs/border-router.md](../docs/border-router.md).

## Build and flash

```bash
scripts/build.sh ot-rcp
scripts/flash.sh ot-rcp
```

The board then shows up as `usb-Nordic_Semiconductor_ASA_Thread_Co-Processor_<serial>-if00` in `/dev/serial/by-id/`: put that path into `RCP_DEVICE` in `.env`.

## Our changes to the sample

Only `boards/promicro_nrf52840_nrf52840_uf2.*`:

| File | |
|---|---|
| `.overlay` | Spinel goes over the board's USB CDC ACM port (`zephyr,ot-uart`) |
| `.conf` | `CONFIG_UART_CONSOLE=n` and `CONFIG_BOOT_BANNER=n`: no console text on the Spinel port, it would break the frames |

The board has no shell. Do not open its port with picocom while the Border Router is running.
