/*
 * door_sensor.c
 *
 * Door/contact input handling for IAS Zone devices (ZG-102Z V3.8 board).
 * Battery measurement, poll intervals and reachability windows belong to the
 * stock code: read_sensor_and_show() refreshes the battery attributes on the
 * measure interval, app_fastPollWindow() (called from task_keys()) polls the
 * device after a button press, and app_pollRateApply() forces a fast poll
 * while an OTA download runs. This module reads the input pin, updates the
 * IAS Zone attribute, reports state changes and arms the pin wakeup before
 * the SDK enters low power mode.
 */
#include "tl_common.h"
#include "zb_api.h"
#include "zcl_include.h"
#include "app_main.h"
#include "app_ui.h"
#include "door_sensor.h"

#if DOOR_CONTACT_SENSOR && defined(ZCL_IAS_ZONE)

#define DOOR_ENROLL_RETRY_MS    5000
#define DOOR_BLINK_ON_MS        50
#define DOOR_BLINK_OFF_MS       100
#define DOOR_PERIODIC_REPORT_SEC 3600

static u8 door_open = 0;
static bool door_prev_joined = false;
static u32 door_periodic_sec;
static u32 door_last_enroll_tick;

static u8 door_read_pin(void)
{
	u8 raw = gpio_read(GPIO_DOOR) ? 1 : 0;
	return raw ? DOOR_ON : !DOOR_ON;
}

static void door_set_wakeup(u8 open)
{
#if PM_ENABLE
	cpu_set_gpio_wakeup(GPIO_DOOR, open ? !DOOR_ON : DOOR_ON, 1);
#endif
}

static void door_update_attr(u8 open)
{
	if(open) {
		g_zcl_iasZoneAttrs.zoneStatus |= ZONE_STATUS_BIT_ALARM1;
	} else {
		g_zcl_iasZoneAttrs.zoneStatus &= ~ZONE_STATUS_BIT_ALARM1;
	}
}

static bool door_has_cie(void)
{
	for(u8 i = 0; i < sizeof(g_zcl_iasZoneAttrs.iasCieAddr); i++) {
		if(g_zcl_iasZoneAttrs.iasCieAddr[i]) {
			return true;
		}
	}
	return false;
}

static void door_send_enroll_req(void)
{
	if(!zb_isDeviceJoinedNwk()
			|| !door_has_cie()
			|| g_zcl_iasZoneAttrs.zoneState == ZONE_STATE_ENROLLED) {
		return;
	}

	if(door_last_enroll_tick && !clock_time_exceed(door_last_enroll_tick, DOOR_ENROLL_RETRY_MS * 1000)) {
		return;
	}
	door_last_enroll_tick = clock_time();

	epInfo_t dstEpInfo;
	TL_SETSTRUCTCONTENT(dstEpInfo, 0);
	dstEpInfo.profileId = HA_PROFILE_ID;
	dstEpInfo.dstAddrMode = APS_SHORT_DSTADDR_WITHEP;
	dstEpInfo.dstAddr.shortAddr = 0x0000;
	dstEpInfo.dstEp = SENSOR_DEVICE_ENDPOINT;
	dstEpInfo.txOptions = APS_TX_OPT_ACK_TX;

	zoneEnrollReq_t req;
	req.zoneType = g_zcl_iasZoneAttrs.zoneType;
	req.manufacturerCode = MANUFACTURER_CODE_TELINK;
	zcl_iasZone_enrollReqCmd(SENSOR_DEVICE_ENDPOINT, &dstEpInfo, TRUE, &req);
}

static void door_send_status(u8 open)
{
	if(!zb_isDeviceJoinedNwk()) {
		return;
	}

	epInfo_t dstEpInfo;
	TL_SETSTRUCTCONTENT(dstEpInfo, 0);
	dstEpInfo.profileId = HA_PROFILE_ID;
	if(door_has_cie() && g_zcl_iasZoneAttrs.zoneState == ZONE_STATE_ENROLLED) {
		dstEpInfo.dstAddrMode = APS_LONG_DSTADDR_WITHEP;
		TL_SETSTRUCTCONTENT(dstEpInfo.dstAddr.extAddr, 0);
		for(u8 i = 0; i < sizeof(g_zcl_iasZoneAttrs.iasCieAddr); i++) {
			dstEpInfo.dstAddr.extAddr[i] = g_zcl_iasZoneAttrs.iasCieAddr[i];
		}
	} else {
		dstEpInfo.dstAddrMode = APS_SHORT_DSTADDR_WITHEP;
		dstEpInfo.dstAddr.shortAddr = 0x0000;
	}
	dstEpInfo.dstEp = SENSOR_DEVICE_ENDPOINT;
	dstEpInfo.txOptions = APS_TX_OPT_ACK_TX;

	zoneStatusChangeNoti_t noti;
	noti.zoneStatus = g_zcl_iasZoneAttrs.zoneStatus;
	noti.extStatus = 0;
	noti.zoneId = g_zcl_iasZoneAttrs.zoneId;
	noti.delay = 0;

	zcl_iasZone_statusChangeNotificationCmd(SENSOR_DEVICE_ENDPOINT, &dstEpInfo, TRUE, &noti);
}

static void door_handle_pin_edge(u8 open)
{
	door_open = open;
	door_update_attr(open);
	door_set_wakeup(open);
#ifdef USE_BLINK_LED
	light_blink_stop();
	light_blink_start(1, DOOR_BLINK_ON_MS, DOOR_BLINK_OFF_MS);
#endif
	door_send_status(open);
	door_periodic_sec = 0;
}

static void door_handle_join(void)
{
	door_prev_joined = true;
	door_send_status(door_open);
	door_periodic_sec = 0;
}

void door_sensor_force_report(void)
{
	if(!zb_isDeviceJoinedNwk()) {
		return;
	}
	door_open = door_read_pin();
	door_update_attr(door_open);
	door_set_wakeup(door_open);
	door_send_status(door_open);
	door_periodic_sec = 0;
}

void door_sensor_init(void)
{
	door_open = door_read_pin();
	door_update_attr(door_open);
	door_set_wakeup(door_open);
}

void door_sensor_task(void)
{
	u8 open = door_read_pin();

	if(open != door_open) {
		door_handle_pin_edge(open);
	}

	if(zb_isDeviceJoinedNwk()) {
		if(!door_prev_joined) {
			door_handle_join();
		}
		door_send_enroll_req();
	} else {
		door_prev_joined = false;
	}
}

void door_sensor_periodic_report(u16 uptime_sec)
{
	if(!zb_isDeviceJoinedNwk() || !uptime_sec) {
		return;
	}

	door_periodic_sec += uptime_sec;
	if(door_periodic_sec < DOOR_PERIODIC_REPORT_SEC) {
		return;
	}

	door_sensor_force_report();
}

void door_sensor_prepare_sleep(void)
{
	door_set_wakeup(door_read_pin());
}

#endif /* DOOR_CONTACT_SENSOR && ZCL_IAS_ZONE */
