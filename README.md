<!-- MESHDOG FORK NOTE: this section is for the agoeee/firmware_hotdog fork only.
     Remove everything from here to "END MESHDOG FORK NOTE", and the .github/meshdog screenshots,
     before sending any change to meshtastic/firmware. -->

# MeshDog

**MeshDog** is an unofficial fork of the Meshtastic firmware that gives the LilyGo T-LoRa Pager its own full-screen interface, with a hot dog mascot (or a black mamba theme). It is not made or supported by the Meshtastic project; report MeshDog problems here, not to Meshtastic.

It keeps everything Meshtastic does over the radio and works with the usual phone, web and command-line apps. On the pager itself it adds:

- Chats: channels and direct messages, delivery status, history kept across restarts
- Nodes: list, search, details, traceroute, position and info requests, favourite, mute, ignore, remove
- Map: node positions, with offline tiles from the SD card (`/tiles/{z}/{x}/{y}.png` or `.jpg`)
- Settings: the same settings the Meshtastic web client offers
- Boot screen, screen transitions, signal bars and two themes

## Screenshots

Rendered from the firmware's own drawing code (the PC test suite), at twice the pager's 480x222 resolution. Names and positions are made up.

| | |
| --- | --- |
| ![Boot screen](.github/meshdog/boot.png) Boot screen | ![Lock screen by day](.github/meshdog/lock-day.png) Lock screen, 6 am to 6 pm |
| ![Lock screen at night](.github/meshdog/lock-night.png) Lock screen at night | ![Home](.github/meshdog/home.png) Home: Messages, Nodes, Map, Settings |
| ![Messages](.github/meshdog/messages.png) Messages | ![A direct message](.github/meshdog/chat.png) A direct message, delivered |
| ![New message](.github/meshdog/new-message.png) New message: pick a contact | ![Nodes](.github/meshdog/nodes.png) Nodes, with scan |
| ![Node details](.github/meshdog/node-details.png) Node details and actions | ![Settings](.github/meshdog/settings.png) Settings |
| ![Black mamba lock screen](.github/meshdog/mamba-lock.png) Black mamba theme | ![Black mamba home](.github/meshdog/mamba-home.png) Black mamba home |
| ![Large text](.github/meshdog/large-text.png) Large text | |

## Getting it

Download the newest build from **[Releases](https://github.com/agoeee/firmware_hotdog/releases/latest)**. No account needed. Each release has two files:

| File | When to use it | Flash at |
| --- | --- | --- |
| `firmware-tlora-pager-meshdog-<version>.bin` | The pager already runs Meshtastic or MeshDog (settings are kept) | `0x10000` |
| `firmware-tlora-pager-meshdog-<version>.factory.bin` | Coming from MeshCore or other firmware, or not sure: erase the flash first | `0x0` |

## Flashing

1. Open [ESP Tool](https://espressif.github.io/esptool-js/) in Chrome or Edge.
2. Plug the pager in by USB and click **Connect**. If it does not appear, hold BOOT while plugging it in.
3. For the factory file, click **Erase Flash** first.
4. Add the file at the address from the table and click **Program**, then reset the pager.
5. On a fresh install, set **Settings > LoRa > Region**; the radio does not transmit until a region is set.

Do not update from the Meshtastic app: that installs stock Meshtastic and removes MeshDog. To build it yourself: `pio run -e tlora-pager-meshdog`.

## Licence

GPL-3.0, the same as Meshtastic (see [LICENSE](LICENSE)). The original Meshtastic README follows.

<!-- END MESHDOG FORK NOTE -->

<div align="center" markdown="1">

<img src=".github/meshtastic_logo.png" alt="Meshtastic Logo" width="80"/>
<h1>Meshtastic Firmware</h1>

![GitHub release downloads](https://img.shields.io/github/downloads/meshtastic/firmware/total)
[![CI](https://img.shields.io/github/actions/workflow/status/meshtastic/firmware/main_matrix.yml?branch=master&label=actions&logo=github&color=yellow)](https://github.com/meshtastic/firmware/actions/workflows/ci.yml)
[![CLA assistant](https://cla-assistant.io/readme/badge/meshtastic/firmware)](https://cla-assistant.io/meshtastic/firmware)
[![Fiscal Contributors](https://opencollective.com/meshtastic/tiers/badge.svg?label=Fiscal%20Contributors&color=deeppink)](https://opencollective.com/meshtastic/)
[![Vercel](https://img.shields.io/static/v1?label=Powered%20by&message=Vercel&style=flat&logo=vercel&color=000000)](https://vercel.com?utm_source=meshtastic&utm_campaign=oss)
[![MemBrowse](https://membrowse.com/badge.svg)](https://membrowse.com/public/meshtastic/firmware)

<a href="https://trendshift.io/repositories/5524" target="_blank"><img src="https://trendshift.io/api/badge/repositories/5524" alt="meshtastic%2Ffirmware | Trendshift" style="width: 250px; height: 55px;" width="250" height="55"/></a>

</div>

</div>

<div align="center">
	<a href="https://meshtastic.org">Website</a>
	-
	<a href="https://meshtastic.org/docs/">Documentation</a>
</div>

## Overview

This repository contains the official device firmware for Meshtastic, an open-source LoRa mesh networking project designed for long-range, low-power communication without relying on internet or cellular infrastructure. The firmware supports various hardware platforms, including ESP32, nRF52, RP2040/RP2350, and Linux-based devices.

Meshtastic enables text messaging, location sharing, and telemetry over a decentralized mesh network, making it ideal for outdoor adventures, emergency preparedness, and remote operations.

### Get Started

- 🔧 **[Building Instructions](https://meshtastic.org/docs/development/firmware/build)** - Learn how to compile the firmware from source.
- ⚡ **[Flashing Instructions](https://meshtastic.org/docs/getting-started/flashing-firmware/)** - Install or update the firmware on your device.

Join our community and help improve Meshtastic! 🚀

## Stats

![Alt](https://repobeats.axiom.co/api/embed/8025e56c482ec63541593cc5bd322c19d5c0bdcf.svg "Repobeats analytics image")
