# ot-rcp: Border Router radio

Firmware for the one board that serves as the radio of the [Border Router](../docs/border-router.md): an OpenThread **Radio Co-Processor** (RCP), based on Nordic's coprocessor sample.

## Behaviour

- The board runs only the 802.15.4 radio; the Thread stack runs in `otbr-agent` on the laptop and talks to the board over USB using the Spinel protocol.
- It shows up as `usb-Zephyr_Project_Thread_Co-Processor_<serial>-if00` in `/dev/serial/by-id/`: put the full path into `RCP_DEVICE` in `.env`.
- It has no shell. Do not open its port with picocom while the Border Router is running.

## Build variants

None. [Build and flash](../README.md#building-and-flashing) as `ot-rcp`.

## Configuration

Our changes to the sample are only in `boards/promicro_nrf52840_nrf52840_uf2.*`:

| File | Description |
|---|---|
| `.overlay` | Spinel goes over the board's USB CDC ACM port (`zephyr,ot-uart`) |
| `.conf` | `CONFIG_UART_CONSOLE=n` and `CONFIG_BOOT_BANNER=n`: no console text on the Spinel port, it would break the frames |
