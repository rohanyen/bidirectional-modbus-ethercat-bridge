/*
 * ecat_modbus_bridge.c
 *
 * EtherCAT <-> Modbus TCP Translation Layer
 * NXP RIOP Board (MIMXRT1189) — CM33 Core
 *
 * Copyright 2025 NXP / Rabban Engineering
 *
 * Architecture:
 *
 *   TwinCAT PC                   RIOP CM33                  Field Device
 *   ──────────                   ─────────                  ────────────
 *   EtherCAT         ENET3       ecat_modbus_bridge         ENET4    Modbus TCP
 *   Master    ◄────────────────► (this file)        ◄──────────────► Slave
 *                                     │
 *                            modbus_tcp.c (FC03/FC16)
 *
 * Thread safety:
 *   g_bridge_regs[] is written by this module and read by modbus_tcp layer.
 *   Both run on CM33 FreeRTOS. Use taskENTER_CRITICAL() for atomic 16-bit
 *   register access if needed.
 */

#include "ecat_modbus_bridge.h"
#include "modbus_tcp.h"                 /* g_modbus_data, modbus_tcp_poll() */
#include "fsl_debug_console.h"

/* EtherCAT PDO variables (defined in goal_appl_ecat_objects.c) */
#include "goal_appl_ecat_objects.h"

#include "FreeRTOS.h"
#include "task.h"

/****************************************************************************/
/* Internal state */
/****************************************************************************/
static bridge_status_t  s_status     = BRIDGE_STATUS_NOT_INIT;
static bridge_stats_t   s_stats      = {0};
static uint32_t         s_poll_accum = 0;   /* ms accumulator for refresh timer */

/* Local shadow of last EtherCAT outputs sent to Modbus (change detection) */
static uint8_t  s_last_led_output  = 0xFF; /* 0xFF = uninitialised */
static uint32_t s_last_u32_output  = 0xFFFFFFFF;

/* Modbus poll interval for Modbus->EtherCAT refresh */
#define BRIDGE_MODBUS_POLL_MS   200U    /* Read Modbus every 200ms */

/****************************************************************************/
/* Helpers — read Modbus register from g_modbus_data */
/****************************************************************************/
static uint16_t bridge_read_reg(uint8_t addr)
{
    if (addr >= MODBUS_MAX_REGS) return 0;
    return g_modbus_data.regs[addr];
}

/****************************************************************************/
/* Helpers — write Modbus register into g_modbus_data for Modbus TCP Master */
/*            to send out (FC16) on next poll cycle                          */
/****************************************************************************/
static void bridge_write_reg(uint8_t addr, uint16_t val)
{
    if (addr >= MODBUS_MAX_REGS) return;
    taskENTER_CRITICAL();
    g_modbus_data.regs[addr] = val;
    taskEXIT_CRITICAL();
}

/****************************************************************************/
/* Public API */
/****************************************************************************/

bridge_status_t ecat_modbus_bridge_init(void)
{
    PRINTF("[BRIDGE] EtherCAT<->Modbus bridge initializing...\r\n");

    /* Clear register shadow and stats */
    s_last_led_output = 0xFF;
    s_last_u32_output = 0xFFFFFFFF;
    s_poll_accum      = 0;

    /* Zero the stats */
    s_stats.ecat_to_modbus_count = 0;
    s_stats.modbus_to_ecat_count = 0;
    s_stats.modbus_read_errors   = 0;
    s_stats.modbus_write_errors  = 0;
    s_stats.last_update_tick     = 0;

    s_status = BRIDGE_STATUS_OK;

    PRINTF("[BRIDGE] Register map:\r\n");
    PRINTF("  Reg 0  = LED output        (EtherCAT->Modbus)\r\n");
    PRINTF("  Reg 1  = U32 output LOW    (EtherCAT->Modbus)\r\n");
    PRINTF("  Reg 2  = U32 output HIGH   (EtherCAT->Modbus)\r\n");
    PRINTF("  Reg 3  = Button input      (Modbus->EtherCAT)\r\n");
    PRINTF("  Reg 4  = Button count      (Modbus->EtherCAT)\r\n");
    PRINTF("  Reg 5  = U32 input LOW     (Modbus->EtherCAT)\r\n");
    PRINTF("  Reg 6  = U32 input HIGH    (Modbus->EtherCAT)\r\n");
    PRINTF("[BRIDGE] Bridge ready.\r\n");

    return BRIDGE_STATUS_OK;
}

/*──────────────────────────────────────────────────────────────────────────
 * Direction 1: EtherCAT Output PDOs -> Modbus Holding Registers
 *
 * EtherCAT master (TwinCAT) writes:
 *   applU8LedOutput   -> Reg 0  (LED command to field device)
 *   applVarU32Output  -> Reg 1 (low), Reg 2 (high)
 *──────────────────────────────────────────────────────────────────────────*/
bridge_status_t ecat_modbus_bridge_ecat_to_modbus(void)
{
    if (s_status == BRIDGE_STATUS_NOT_INIT)
    {
        return BRIDGE_STATUS_NOT_INIT;
    }

    /* Change detection — only write to Modbus if value changed */
    uint8_t  led = applU8LedOutput;
    uint32_t u32 = applVarU32Output;

    if (led == s_last_led_output && u32 == s_last_u32_output)
    {
        return BRIDGE_STATUS_OK; /* Nothing changed */
    }

    PRINTF("[BRIDGE] EtherCAT->Modbus: LED=%d U32=0x%08lX\r\n",
           (int)led, (unsigned long)u32);

    /* Write LED output to Modbus Reg 0 */
    bridge_write_reg(BRIDGE_REG_LED_OUTPUT, (uint16_t)led);

    /* Write U32 output split across Reg 1 (low) and Reg 2 (high) */
    bridge_write_reg(BRIDGE_REG_U32_OUTPUT_LOW,  (uint16_t)(u32 & 0xFFFF));
    bridge_write_reg(BRIDGE_REG_U32_OUTPUT_HIGH, (uint16_t)(u32 >> 16));

    /* Mark data as pending write (Modbus TCP Master will send FC16) */
    g_modbus_data.valid = 1;

    /* Update shadow */
    s_last_led_output = led;
    s_last_u32_output = u32;

    s_stats.ecat_to_modbus_count++;
    s_stats.last_update_tick = xTaskGetTickCount();

    return BRIDGE_STATUS_OK;
}

/*──────────────────────────────────────────────────────────────────────────
 * Direction 2: Modbus Holding Registers -> EtherCAT Input PDOs
 *
 * Modbus slave holds:
 *   Reg 3 -> applU8ButtonInput    (button state for TwinCAT)
 *   Reg 4 -> applU8ButtonCntInput (button count for TwinCAT)
 *   Reg 5 -> applVarU32Input low word
 *   Reg 6 -> applVarU32Input high word
 *──────────────────────────────────────────────────────────────────────────*/
bridge_status_t ecat_modbus_bridge_modbus_to_ecat(void)
{
    if (s_status == BRIDGE_STATUS_NOT_INIT)
    {
        return BRIDGE_STATUS_NOT_INIT;
    }

    /* Only update if Modbus data is valid (fresh from FC03 response) */
    if (!g_modbus_data.valid)
    {
        s_stats.modbus_read_errors++;
        return BRIDGE_STATUS_MODBUS_ERROR;
    }

    /* Read registers from Modbus data */
    uint16_t btn     = bridge_read_reg(BRIDGE_REG_BUTTON_INPUT);
    uint16_t btn_cnt = bridge_read_reg(BRIDGE_REG_BUTTON_CNT_INPUT);
    uint16_t u32_lo  = bridge_read_reg(BRIDGE_REG_U32_INPUT_LOW);
    uint16_t u32_hi  = bridge_read_reg(BRIDGE_REG_U32_INPUT_HIGH);

    /* Reconstruct U32 from two 16-bit registers */
    uint32_t u32_in = ((uint32_t)u32_hi << 16) | (uint32_t)u32_lo;

    /* Write to EtherCAT PDO input variables */
    applU8ButtonInput    = (uint8_t)(btn & 0xFF);
    applU8ButtonCntInput = (uint8_t)(btn_cnt & 0xFF);
    applVarU32Input      = u32_in;

    PRINTF("[BRIDGE] Modbus->EtherCAT: BTN=%d CNT=%d U32=0x%08lX\r\n",
           (int)applU8ButtonInput,
           (int)applU8ButtonCntInput,
           (unsigned long)applVarU32Input);

    s_stats.modbus_to_ecat_count++;
    s_stats.last_update_tick = xTaskGetTickCount();

    return BRIDGE_STATUS_OK;
}

/*──────────────────────────────────────────────────────────────────────────
 * Poll function — call every 100ms from FreeRTOS task
 *──────────────────────────────────────────────────────────────────────────*/
void ecat_modbus_bridge_poll(uint32_t elapsed_ms)
{
    if (s_status == BRIDGE_STATUS_NOT_INIT)
        return;

    /* Always drive the Modbus TCP state machine */
    modbus_tcp_poll();

    /* Refresh EtherCAT inputs from Modbus at configured interval */
    s_poll_accum += elapsed_ms;
    if (s_poll_accum >= BRIDGE_MODBUS_POLL_MS)
    {
        s_poll_accum = 0;
        ecat_modbus_bridge_modbus_to_ecat();
    }
}

/*──────────────────────────────────────────────────────────────────────────
 * Stats and status getters
 *──────────────────────────────────────────────────────────────────────────*/
void ecat_modbus_bridge_get_stats(bridge_stats_t *stats)
{
    if (stats != NULL)
        *stats = s_stats;
}

bridge_status_t ecat_modbus_bridge_get_status(void)
{
    return s_status;
}
