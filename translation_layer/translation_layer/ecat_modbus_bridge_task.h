/*
 * ecat_modbus_bridge_task.h
 * FreeRTOS task wrapper for EtherCAT<->Modbus bridge
 */

#ifndef ECAT_MODBUS_BRIDGE_TASK_H
#define ECAT_MODBUS_BRIDGE_TASK_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create and start the bridge FreeRTOS task
 *
 * Call this from riop_appl_init() in riop_ECAT_M33LEADER.c
 * The task waits 8 seconds for GOAL network init, then starts
 * the Modbus TCP master and translation bridge.
 */
void ecat_modbus_bridge_task_start(void);

#ifdef __cplusplus
}
#endif

#endif /* ECAT_MODBUS_BRIDGE_TASK_H */
