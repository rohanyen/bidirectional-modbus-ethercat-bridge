# Bidirectional Modbus ↔ EtherCAT Protocol Bridge

A bidirectional protocol bridge that translates Modbus RTU/TCP frames to EtherCAT packets and vice versa, enabling legacy Modbus-based industrial equipment to integrate into modern EtherCAT-based automation networks without hardware replacement.

## Overview

Industrial automation lines often mix legacy Modbus devices with newer EtherCAT-based real-time control systems. This project implements a translation layer that sits between the two protocol stacks, converting frames in both directions so legacy devices can participate in real-time EtherCAT networks.

```
 Modbus Device  <--RTU/TCP-->  [ Translation Layer ]  <--EtherCAT-->  EtherCAT Master/Network
```

## Repository Structure

```
.
├── translation_layer/   # Custom frame translation logic (Modbus <-> EtherCAT)
├── modbus_stack/         # Modbus RTU/TCP stack (libmodbus, open source)
├── ethercat_stack/        # EtherCAT stack (NXP RIOP, public-distribution licensed)
└── README.md
```

## Components

**Translation Layer** — Custom-built logic that parses incoming Modbus/EtherCAT frames, maps registers/objects between the two protocols, and re-frames outgoing packets. This is the original contribution of this project.

**Modbus Stack** — This public version uses [libmodbus](https://github.com/stephane/libmodbus), an open-source LGPL-licensed Modbus library, as a stand-in for the protocol-side logic. (Note: the original implementation used a vendor-specific modular Modbus stack built on AT32 microcontroller hardware; that implementation is proprietary to the organization it was built for and is not included here. libmodbus is functionally equivalent for demonstrating the translation layer's design.)

**EtherCAT Stack** — Built on [NXP's RIOP reference design](https://github.com/nxp-real-time-edge-sw/rd-riop), distributed here under NXP's Online Code Hosting Software License, which permits standalone source redistribution for use with NXP-based Authorized Systems. See `ethercat_stack/LICENSE` for full terms. Note: this project also depends on NXP's RIOP-APP-GLUE application layer, which is licensed under a separate, more restrictive NXP agreement that does not permit redistribution; it is therefore **not included** in this repository. To build the full stack, obtain RIOP-APP-GLUE directly from NXP.

## Background

This protocol bridge was originally developed as part of an embedded systems internship focused on industrial automation. It was built and tested on NXP hardware using the vendor's EtherCAT stack and a modular, in-house Modbus implementation. This repository is a public-safe reproduction of the design, substituting open-source/public-license components where the original dependencies are proprietary, to demonstrate the architecture and translation logic without exposing any third-party IP.

## License

- `translation_layer/` — © the author, all rights reserved unless otherwise noted.
- `modbus_stack/` — libmodbus, LGPL-2.1. See `modbus_stack/LICENSE` / `COPYING`.
- `ethercat_stack/` — NXP RIOP, NXP Online Code Hosting Software License. See `ethercat_stack/LICENSE`.

## Author

Rohan Yenigalla