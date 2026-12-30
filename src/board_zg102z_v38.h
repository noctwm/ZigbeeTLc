/*
 * board_zg102z_v38.h
 *
 * Hobeian ZG-102Z door/contact sensor, black PCB marked "V3.8".
 * Chip: TLSR8253F512AT32 (512 KB flash)
 */
#ifndef _BOARD_ZG102Z_V38_H_
#define _BOARD_ZG102Z_V38_H_

#include "version_cfg.h"

#if (BOARD == BOARD_ZG102Z_V38)

#define DEV_SERVICES (SERVICE_ZIGBEE | SERVICE_OTA | SERVICE_LED)

// Debug LED blinks: 1 = bench build (any radio RX/TX + power-on blink), 0 = release
#ifndef DOOR_SENSOR_DEBUG
#define DOOR_SENSOR_DEBUG           1
#endif

#define DOOR_CONTACT_SENSOR     1
#define ZCL_IAS_ZONE_SUPPORT    1

#define BLE_MODEL_STR           "ZG102Z_V38"
#define BLE_MAN_STR             "HOBEIAN"

#define ZCL_BASIC_MFG_NAME      {7,'H','O','B','E','I','A','N'} // HOBEIAN
#define ZCL_BASIC_MODEL_ID      {10,'Z','G','1','0','2','Z','_','V','3','8'} // ZG102Z_V38

// Battery & RF power
#define USE_BATTERY             BATTERY_2AAA

// No periodic environment sensor; wake mainly on door/button.
#define READ_SENSOR_TIMER_SEC       240
#define READ_SENSOR_TIMER_MAX_SEC   240

// Display
#define USE_DISPLAY             0

// Door contact input: PC1 (reed / optocoupler output, open-collector).
// DOOR_ON: level on PC1 that means "door open". Verify polarity on first bring-up.
#define GPIO_DOOR               GPIO_PC1
#define DOOR_ON                 1
#define PC1_FUNC                AS_GPIO
#define PC1_OUTPUT_ENABLE       0
#define PC1_INPUT_ENABLE        1
#define PULL_WAKEUP_SRC_PC1     PM_PIN_UP_DOWN_FLOAT // no internal resistor: PCB has an external 1M pull-up on PC1

// Button: PB6, active low, one side to GND.
#define BUTTON1                 GPIO_PB6
#define BUTTON1_ON              0
#define PB6_FUNC                AS_GPIO
#define PB6_OUTPUT_ENABLE       0
#define PB6_INPUT_ENABLE        1
#define PULL_WAKEUP_SRC_PB6     PM_PIN_PULLUP_10K

// LED: PB4. Adjust LED_ON if the drive is inverted on this PCB.
#define USE_BLINK_LED           1
#define LED_ON                  0
#define LED_OFF                 1
#define GPIO_LED                GPIO_PB4
#define PB4_FUNC                AS_GPIO
#define PB4_OUTPUT_ENABLE       1
#define PB4_INPUT_ENABLE        0
#define PB4_DATA_OUT            LED_OFF

// No I2C sensor on this board.
#define USE_I2C_DRV             I2C_DRV_NONE
#define USE_SENSOR_CHT8305      0
#define USE_SENSOR_CHT8215      0
#define USE_SENSOR_AHT20_30     0
#define USE_SENSOR_SHT4X        0
#define USE_SENSOR_SHTC3        0
#define USE_SENSOR_SHT30        0

// Battery sense: PB1 (ADC input B1P).
#define SHL_ADC_VBAT            B1P // see in adc.h ADC_InputPchTypeDef
#define GPIO_VBAT               GPIO_PB1
#define PB1_INPUT_ENABLE        0
#define PB1_DATA_OUT            0
#define PB1_OUTPUT_ENABLE       0
#define PB1_FUNC                AS_GPIO

#if ZBHCI_UART
    #error please configurate uart PIN!!!!!!
#endif

// DEBUG
#if UART_PRINTF_MODE
	#define	DEBUG_INFO_TX_PIN	    GPIO_SWS //print
#endif

// PA7, shared with the SWS pad on TLSR825x (SDK_z/platform/chip_8258/gpio.h:51).
#ifndef DEBUG_INFO_TX_PIN
    #define DEBUG_INFO_TX_PIN       GPIO_SWS
#endif

#define init_sensor()

#endif // BOARD == BOARD_ZG102Z_V38
#endif /* _BOARD_ZG102Z_V38_H_ */
