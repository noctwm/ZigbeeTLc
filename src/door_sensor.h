#ifndef _DOOR_SENSOR_H_
#define _DOOR_SENSOR_H_

#include "types.h"

// Reachability window after a button press, passed to app_fastPollWindow()
#define DOOR_BUTTON_AWAKE_SEC       60

void door_sensor_init(void);
void door_sensor_task(void);
void door_sensor_periodic_report(u16 uptime_sec);
void door_sensor_prepare_sleep(void);
void door_sensor_force_report(void);
void door_sensor_aps_conf(void *arg);

#endif // _DOOR_SENSOR_H_
