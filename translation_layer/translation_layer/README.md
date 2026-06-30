# EtherCAT ↔ Modbus TCP Translation Layer
## NXP RIOP Board (MIMXRT1189) — CM33 Core

This module implements a bidirectional translation layer between the EtherCAT slave stack (GOAL) and a Modbus TCP master running on the NXP RIOP board.

---

## Architecture

```
TwinCAT PC              RIOP CM33 (this module)          Field Device
──────────              ───────────────────────          ────────────
EtherCAT       ENET3    ecat_modbus_bridge.c     ENET4   Modbus TCP
Master  ◄─────────────► (Translation Layer) ◄──────────► Slave
                                │
                         modbus_tcp.c
                         (FC03 read / FC16 write)
```

---

## Files

| File | Purpose |
|------|---------|
| `ecat_modbus_bridge.h` | Public API and register map definitions |
| `ecat_modbus_bridge.c` | Core translation logic (both directions) |
| `ecat_modbus_bridge_task.h` | FreeRTOS task header |
| `ecat_modbus_bridge_task.c` | FreeRTOS task that runs the bridge at 100ms intervals |

---

## Modbus Register Map

| Register | Direction | Description |
|----------|-----------|-------------|
| Reg 0 | EtherCAT → Modbus | LED output from TwinCAT |
| Reg 1 | EtherCAT → Modbus | U32 mirror output (low 16 bits) |
| Reg 2 | EtherCAT → Modbus | U32 mirror output (high 16 bits) |
| Reg 3 | Modbus → EtherCAT | Button input state |
| Reg 4 | Modbus → EtherCAT | Button press counter |
| Reg 5 | Modbus → EtherCAT | U32 mirror input (low 16 bits) |
| Reg 6 | Modbus → EtherCAT | U32 mirror input (high 16 bits) |
| Reg 7–31 | — | Reserved for future sensor data |

---

## How to Integrate

### Step 1 — Copy files into M33LEADER source folder

```
C:\rd-riop-ecat\riop_ECAT\M33LEADER\source\
    ecat_modbus_bridge.h
    ecat_modbus_bridge.c
    ecat_modbus_bridge_task.h
    ecat_modbus_bridge_task.c
```

### Step 2 — Add to CMakeLists.txt

Find the sources section in `M33LEADER/CMakeLists.txt` and add:

```cmake
source/ecat_modbus_bridge.c
source/ecat_modbus_bridge.h
source/ecat_modbus_bridge_task.c
source/ecat_modbus_bridge_task.h
```

### Step 3 — Start the bridge task from riop_ECAT_M33LEADER.c

```c
#include "ecat_modbus_bridge_task.h"

int riop_appl_init(void)
{
    PRINTF("RIOP M33 Application Initialization..\r\n");
    ecat_modbus_bridge_task_start();   // <- add this
    return 0;
}
```

### Step 4 — Hook EtherCAT callback in goal_appl_ecat.c

In the EtherCAT sync callback, call the EtherCAT→Modbus translation:

```c
#include "ecat_modbus_bridge.h"

GOAL_STATUS_T appl_ecatCallback(GOAL_ECAT_T *pHdlEcat,
                                 GOAL_ECAT_CB_ID_T id,
                                 GOAL_ECAT_CB_DATA_T *pCb)
{
    switch (id)
    {
        case GOAL_ECAT_CB_ID_SYNC:
            /* Translate EtherCAT outputs to Modbus registers */
            ecat_modbus_bridge_ecat_to_modbus();
            break;
        default:
            break;
    }
    return GOAL_OK;
}
```

### Step 5 — Configure Modbus server IP in modbus_tcp.h

Edit `modbus_tcp.h` to point to your Modbus slave device IP:

```c
#define MODBUS_SERVER_IP0   192
#define MODBUS_SERVER_IP1   168
#define MODBUS_SERVER_IP2   1
#define MODBUS_SERVER_IP3   100   // <- change to your device IP
#define MODBUS_SERVER_PORT  502
#define MODBUS_SLAVE_ID     1
```

### Step 6 — Build and flash

Build M7 first, copy binary, then build M33 as per the EtherCAT Bring-Up Guide.

---

## Dependencies

This module depends on:
- `modbus_tcp.c / modbus_tcp.h` — already in M33LEADER/source/
- `goal_appl_ecat_objects.h` — EtherCAT PDO variable declarations (from GOAL stack)
- `FreeRTOS` — already included in the RIOP project
- `lwIP` — already included via GOAL stack

---

## Data Flow Detail

### EtherCAT → Modbus (when TwinCAT writes output PDOs)

```
TwinCAT writes PDO
      │
      ▼
applU8LedOutput      ──► Modbus Reg 0  (FC16 write)
applVarU32Output low  ──► Modbus Reg 1  (FC16 write)
applVarU32Output high ──► Modbus Reg 2  (FC16 write)
      │
      ▼
Field device receives LED command and U32 value
```

### Modbus → EtherCAT (every 200ms, polled by bridge task)

```
Field device holds Modbus registers
      │
      ▼ FC03 read
Modbus Reg 3  ──► applU8ButtonInput
Modbus Reg 4  ──► applU8ButtonCntInput
Modbus Reg 5  ──► applVarU32Input low
Modbus Reg 6  ──► applVarU32Input high
      │
      ▼
TwinCAT reads updated PDO inputs from RIOP
```

---

## Board Reference

| Port | Purpose |
|------|---------|
| ENET3 (middle jack) | EtherCAT — connects to TwinCAT PC |
| ENET4 (left jack) | Modbus TCP — connects to field device |

---

## License

NXP Proprietary — for use with NXP RIOP (PLCIOKIT) hardware only.
