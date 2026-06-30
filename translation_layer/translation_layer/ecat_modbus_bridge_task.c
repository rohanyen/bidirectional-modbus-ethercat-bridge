/*
 * ecat_modbus_bridge_task.c
 *
 * FreeRTOS task wrapper for EtherCAT<->Modbus bridge
 * NXP RIOP Board (MIMXRT1189) — CM33 Core
 *
 * HOW TO INTEGRATE:
 *
 *   In your riop_ECAT_M33LEADER.c (riop_appl_init function), add:
 *
 *       #include "ecat_modbus_bridge_task.h"
 *
 *       int riop_appl_init(void)
 *       {
 *           PRINTF("RIOP M33 Application Initialization..\r\n");
 *           ecat_modbus_bridge_task_start();   // <- add this line
 *           return 0;
 *       }
 *
 *   In your goal_appl_ecat.c EtherCAT callback (GOAL_ECAT_CB_ID_SYNC), add:
 *
 *       #include "ecat_modbus_bridge.h"
 *
 *       case GOAL_ECAT_CB_ID_SYNC:
 *           ecat_modbus_bridge_ecat_to_modbus();   // <- add this
 *           break;
 */

#include "ecat_modbus_bridge_task.h"
#include "ecat_modbus_bridge.h"
#include "modbus_tcp.h"
#include "fsl_debug_console.h"

#include "FreeRTOS.h"
#include "task.h"

/****************************************************************************/
/* Task config */
/****************************************************************************/
#define BRIDGE_TASK_STACK_SIZE  (configMINIMAL_STACK_SIZE + 512)
#define BRIDGE_TASK_PRIORITY    3U
#define BRIDGE_TASK_PERIOD_MS   100U    /* Run every 100ms */

/* Network init delay — GOAL initializes network AFTER riop_appl_init returns */
#define BRIDGE_NETWORK_WAIT_MS  8000U

/****************************************************************************/
/* Task */
/****************************************************************************/
static void bridge_task(void *pvParameters)
{
    (void)pvParameters;
    TickType_t xLastWakeTime;
    bridge_stats_t stats;
    uint32_t log_counter = 0;

    PRINTF("[BRIDGE TASK] Started. Waiting %d ms for GOAL network init...\r\n",
           BRIDGE_NETWORK_WAIT_MS);

    /* Wait for GOAL stack to initialize the network (ENET4 / lwIP) */
    vTaskDelay(pdMS_TO_TICKS(BRIDGE_NETWORK_WAIT_MS));

    /* Initialize Modbus TCP master */
    PRINTF("[BRIDGE TASK] Initializing Modbus TCP master...\r\n");
    modbus_tcp_init();

    /* Initialize the bridge */
    PRINTF("[BRIDGE TASK] Initializing EtherCAT<->Modbus bridge...\r\n");
    ecat_modbus_bridge_init();

    PRINTF("[BRIDGE TASK] Bridge running. Poll period: %d ms\r\n",
           BRIDGE_TASK_PERIOD_MS);

    xLastWakeTime = xTaskGetTickCount();

    for (;;)
    {
        /* Poll bridge — drives Modbus TCP and refreshes EtherCAT inputs */
        ecat_modbus_bridge_poll(BRIDGE_TASK_PERIOD_MS);

        /* Print stats every 10 seconds */
        log_counter++;
        if (log_counter >= 100)
        {
            log_counter = 0;
            ecat_modbus_bridge_get_stats(&stats);
            PRINTF("[BRIDGE TASK] Stats: ECAT->MB=%lu  MB->ECAT=%lu  "
                   "ReadErr=%lu  WriteErr=%lu\r\n",
                   (unsigned long)stats.ecat_to_modbus_count,
                   (unsigned long)stats.modbus_to_ecat_count,
                   (unsigned long)stats.modbus_read_errors,
                   (unsigned long)stats.modbus_write_errors);
        }

        /* Sleep until next period */
        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(BRIDGE_TASK_PERIOD_MS));
    }
}

/****************************************************************************/
/* Public — start the bridge task */
/****************************************************************************/
void ecat_modbus_bridge_task_start(void)
{
    BaseType_t result;

    result = xTaskCreate(
        bridge_task,
        "ECAT_MB_BRIDGE",
        BRIDGE_TASK_STACK_SIZE,
        NULL,
        BRIDGE_TASK_PRIORITY,
        NULL
    );

    if (result != pdPASS)
    {
        PRINTF("[BRIDGE TASK] ERROR: Failed to create bridge task!\r\n");
    }
    else
    {
        PRINTF("[BRIDGE TASK] Task created successfully.\r\n");
    }
}
