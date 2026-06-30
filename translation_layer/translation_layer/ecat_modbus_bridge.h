/*
 * ecat_modbus_bridge.h
 *
 * EtherCAT <-> Modbus TCP Translation Layer
 * NXP RIOP Board (MIMXRT1189) — CM33 Core
 *
 * Direction 1: EtherCAT Master -> Modbus TCP Slave
 *   TwinCAT writes EtherCAT output PDOs
 *   -> Bridge reads them
 *   -> Writes to Modbus holding registers via Modbus TCP Master (FC06/FC16)
 *
 * Direction 2: Modbus TCP Slave -> EtherCAT Master
 *   External device writes Modbus holding registers
 *   -> Bridge reads them via Modbus TCP Master (FC03)
 *   -> Updates EtherCAT input PDOs for TwinCAT to read
 *
 * Register Map (Modbus Holding Registers):
 *   Reg 0  = LED output  (from EtherCAT master -> Modbus slave)
 *   Reg 1  = U32 output low word  (from EtherCAT master -> Modbus slave)
 *   Reg 2  = U32 output high word (from EtherCAT master -> Modbus slave)
 *   Reg 3  = Button input (from Modbus slave -> EtherCAT master)
 *   Reg 4  = Button count (from Modbus slave -> EtherCAT master)
 *   Reg 5  = U32 input low word   (from Modbus slave -> EtherCAT master)
 *   Reg 6  = U32 input high word  (from Modbus slave -> EtherCAT master)
 *   Reg 7-31 = Reserved for future sensor data
 *
 * Usage:
 *   1. Call ecat_modbus_bridge_init() once after both stacks are ready
 *   2. Call ecat_modbus_bridge_ecat_to_modbus() when EtherCAT PDO output changes
 *   3. Call ecat_modbus_bridge_modbus_to_ecat() periodically to refresh EtherCAT inputs
 *   4. Call ecat_modbus_bridge_poll() from your main FreeRTOS task every 100ms
 */

#ifndef ECAT_MODBUS_BRIDGE_H
#define ECAT_MODBUS_BRIDGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/****************************************************************************/
/* Register Map Defines */
/****************************************************************************/

/* EtherCAT -> Modbus direction (outputs from EtherCAT master) */
#define BRIDGE_REG_LED_OUTPUT           0   /**< LED command from TwinCAT */
#define BRIDGE_REG_U32_OUTPUT_LOW       1   /**< U32 mirror output low 16 bits */
#define BRIDGE_REG_U32_OUTPUT_HIGH      2   /**< U32 mirror output high 16 bits */

/* Modbus -> EtherCAT direction (inputs to EtherCAT master) */
#define BRIDGE_REG_BUTTON_INPUT         3   /**< Button state from field device */
#define BRIDGE_REG_BUTTON_CNT_INPUT     4   /**< Button press counter */
#define BRIDGE_REG_U32_INPUT_LOW        5   /**< U32 mirror input low 16 bits */
#define BRIDGE_REG_U32_INPUT_HIGH       6   /**< U32 mirror input high 16 bits */

#define BRIDGE_REG_TOTAL                16  /**< Total registers used by bridge */

/****************************************************************************/
/* Bridge Status */
/****************************************************************************/
typedef enum {
    BRIDGE_STATUS_OK           = 0,
    BRIDGE_STATUS_NOT_INIT     = 1,
    BRIDGE_STATUS_MODBUS_ERROR = 2,
    BRIDGE_STATUS_ECAT_ERROR   = 3,
} bridge_status_t;

/****************************************************************************/
/* Bridge Statistics (for debugging) */
/****************************************************************************/
typedef struct {
    uint32_t ecat_to_modbus_count;   /**< Number of EtherCAT->Modbus translations */
    uint32_t modbus_to_ecat_count;   /**< Number of Modbus->EtherCAT translations */
    uint32_t modbus_read_errors;     /**< Modbus read failures */
    uint32_t modbus_write_errors;    /**< Modbus write failures */
    uint32_t last_update_tick;       /**< Tick of last successful update */
} bridge_stats_t;

/****************************************************************************/
/* Public API */
/****************************************************************************/

/**
 * @brief Initialize the EtherCAT<->Modbus bridge
 *
 * Call this once after both the GOAL EtherCAT stack and lwIP Modbus TCP
 * stack are fully initialized. Must be called before any other bridge function.
 *
 * @return BRIDGE_STATUS_OK on success
 */
bridge_status_t ecat_modbus_bridge_init(void);

/**
 * @brief Translate EtherCAT output PDOs to Modbus registers
 *
 * Call this whenever the EtherCAT master (TwinCAT) writes new output values.
 * Typically called from the EtherCAT application callback when new PDO data
 * arrives (GOAL_ECAT_CB_ID_SYNC or after state change to OP).
 *
 * Reads:  applU8LedOutput, applVarU32Output  (EtherCAT PDO outputs)
 * Writes: Modbus holding registers 0, 1, 2   (via Modbus TCP FC16)
 *
 * @return BRIDGE_STATUS_OK on success
 */
bridge_status_t ecat_modbus_bridge_ecat_to_modbus(void);

/**
 * @brief Translate Modbus registers to EtherCAT input PDOs
 *
 * Call this periodically to refresh EtherCAT input PDOs from Modbus data.
 * Typically called every 100-500ms from a FreeRTOS task.
 *
 * Reads:  Modbus holding registers 3, 4, 5, 6  (via Modbus TCP FC03)
 * Writes: applU8ButtonInput, applU8ButtonCntInput, applVarU32Input (EtherCAT PDO inputs)
 *
 * @return BRIDGE_STATUS_OK on success
 */
bridge_status_t ecat_modbus_bridge_modbus_to_ecat(void);

/**
 * @brief Bridge poll function — call every 100ms from FreeRTOS task
 *
 * Handles:
 * - Periodic Modbus->EtherCAT refresh
 * - Modbus TCP connection state management
 * - Error recovery and reconnection
 *
 * @param elapsed_ms  Milliseconds since last call
 */
void ecat_modbus_bridge_poll(uint32_t elapsed_ms);

/**
 * @brief Get bridge statistics for debugging
 *
 * @param stats  Pointer to stats structure to fill
 */
void ecat_modbus_bridge_get_stats(bridge_stats_t *stats);

/**
 * @brief Get current bridge status
 *
 * @return Current bridge_status_t value
 */
bridge_status_t ecat_modbus_bridge_get_status(void);

#ifdef __cplusplus
}
#endif

#endif /* ECAT_MODBUS_BRIDGE_H */
