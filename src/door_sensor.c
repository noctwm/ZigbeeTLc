/*
 * door_sensor.c
 *
 * Door/contact input handling for IAS Zone devices (ZG-102Z V3.8 board).
 * Battery measurement, poll intervals and reachability windows belong to the
 * stock code: read_sensor_and_show() refreshes the battery attributes on the
 * measure interval, app_fastPollWindow() (called from task_keys()) polls the
 * device after a button press, and app_pollRateApply() forces a fast poll
 * while an OTA download runs. This module reads the input pin, updates the
 * IAS Zone attribute, reports state changes (resending until the APS layer
 * confirms delivery) and arms the pin wakeup before the SDK enters low power
 * mode.
 */
#include "tl_common.h"
#include "zb_api.h"
#include "zcl_include.h"
#include "app_main.h"
#include "app_ui.h"
#include "door_sensor.h"

#if DOOR_CONTACT_SENSOR && defined(ZCL_IAS_ZONE)

#define DOOR_SEND_RETRY_MS      2000
#define DOOR_SEND_RETRY_MAX_MS  60000
#define DOOR_BLINK_ON_MS        50
#define DOOR_BLINK_OFF_MS       100
#define DOOR_PERIODIC_REPORT_SEC 3600

static bool door_open;
static bool door_prev_joined;
static u32 door_periodic_sec;
static bool door_status_pending;
static u32 door_send_retry_ms = DOOR_SEND_RETRY_MS;
static ev_timer_event_t *door_send_timerEvt;

static s32 door_send_retry_cb(void *arg);

static bool door_read_pin(void)
{
	u8 raw = gpio_read(GPIO_DOOR) ? 1 : 0;
	return (raw != 0) == (DOOR_ON != 0);
}

static void door_set_wakeup(bool open)
{
#if PM_ENABLE
	cpu_set_gpio_wakeup(GPIO_DOOR, open ? !DOOR_ON : DOOR_ON, 1);
#endif
}

static void door_update_zone_status(bool open)
{
	if(open) {
		g_zcl_iasZoneAttrs.zoneStatus |= ZONE_STATUS_BIT_ALARM1;
	} else {
		g_zcl_iasZoneAttrs.zoneStatus &= ~ZONE_STATUS_BIT_ALARM1;
	}
}

static void door_apply_state(bool open)
{
	door_open = open;
	door_update_zone_status(open);
	door_set_wakeup(open);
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

static void door_schedule_retry(void)
{
	if(!door_send_timerEvt) {
#if DOOR_SENSOR_DEBUG
		sws_printf("doorRetryArm: %d ms\n", door_send_retry_ms);
#endif
		door_send_timerEvt = TL_ZB_TIMER_SCHEDULE(door_send_retry_cb, NULL, door_send_retry_ms);
		if(door_send_retry_ms < DOOR_SEND_RETRY_MAX_MS) {
			door_send_retry_ms = (door_send_retry_ms * 2 > DOOR_SEND_RETRY_MAX_MS) ? DOOR_SEND_RETRY_MAX_MS : door_send_retry_ms * 2;
		}
	}
}

static void door_send_status(void)
{
	if(!zb_isDeviceJoinedNwk()) {
		return;
	}

	epInfo_t dstEpInfo;
	TL_SETSTRUCTCONTENT(dstEpInfo, 0);
	dstEpInfo.profileId = HA_PROFILE_ID;
	if(door_has_cie() && g_zcl_iasZoneAttrs.zoneState == ZONE_STATE_ENROLLED) {
		dstEpInfo.dstAddrMode = APS_LONG_DSTADDR_WITHEP;
		memcpy(dstEpInfo.dstAddr.extAddr, g_zcl_iasZoneAttrs.iasCieAddr, sizeof(g_zcl_iasZoneAttrs.iasCieAddr));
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

#if DOOR_SENSOR_DEBUG
	sws_printf("doorSend: zoneSt %02x id %02x addrMode %d zclSt %d\n", noti.zoneStatus, noti.zoneId, dstEpInfo.dstAddrMode, g_zcl_iasZoneAttrs.zoneState);
#endif

	zcl_iasZone_statusChangeNotificationCmd(SENSOR_DEVICE_ENDPOINT, &dstEpInfo, TRUE, &noti);

	// Delivery is confirmed through the endpoint's APS data-confirm callback
	// (door_sensor_aps_conf()); keep resending the current attribute value
	// until it is confirmed, with a growing gap between attempts.
	door_status_pending = true;
	door_schedule_retry();
}

static void door_report_state(void)
{
	door_send_retry_ms = DOOR_SEND_RETRY_MS;
	if(door_send_timerEvt) {
		TL_ZB_TIMER_CANCEL(&door_send_timerEvt);
	}
	door_send_status();
}

static s32 door_send_retry_cb(void *arg)
{
	door_send_timerEvt = NULL;

	if(!door_status_pending) {
		return -1; // delete timer
	}

	if(!zb_isDeviceJoinedNwk()) {
		// Keep the state pending: door_handle_join() resends it once we are back.
		return -1; // delete timer
	}

#if DOOR_SENSOR_DEBUG
	sws_printf("doorRetry: zoneSt %02x next %d ms\n", g_zcl_iasZoneAttrs.zoneStatus, door_send_retry_ms);
#endif

	// Resends the current zoneStatus, so a newer pin state supersedes the old one.
	door_send_status();

	return -1; // delete timer, door_send_status() re-arms if still unconfirmed
}

static void door_handle_pin_edge(bool open)
{
#if DOOR_SENSOR_DEBUG
	sws_printf("doorEdge: open %d raw %d\n", open ? 1 : 0, gpio_read(GPIO_DOOR) ? 1 : 0);
#endif
	door_apply_state(open);
#ifdef USE_BLINK_LED
	light_blink_stop();
	light_blink_start(1, DOOR_BLINK_ON_MS, DOOR_BLINK_OFF_MS);
#endif
	door_report_state();
	door_periodic_sec = 0;
}

static void door_handle_join(void)
{
#if DOOR_SENSOR_DEBUG
	sws_printf("doorJoin: report state\n");
#endif
	door_prev_joined = true;
	door_report_state();
	door_periodic_sec = 0;
}

void door_sensor_aps_conf(void *arg)
{
	apsdeDataConf_t *pApsDataCnf = (apsdeDataConf_t *)arg;

	if(pApsDataCnf->clusterId != ZCL_CLUSTER_SS_IAS_ZONE || !door_status_pending) {
		return;
	}

	if(pApsDataCnf->status == APS_STATUS_SUCCESS) {
		door_status_pending = false;
		door_send_retry_ms = DOOR_SEND_RETRY_MS;
		if(door_send_timerEvt) {
			TL_ZB_TIMER_CANCEL(&door_send_timerEvt);
		}
	}

#if DOOR_SENSOR_DEBUG
	sws_printf("doorConf: status %02x pending %d retry %d ms\n", pApsDataCnf->status, door_status_pending ? 1 : 0, door_send_retry_ms);
#endif
}

void door_sensor_force_report(void)
{
	if(!zb_isDeviceJoinedNwk()) {
		return;
	}
	door_apply_state(door_read_pin());
	door_report_state();
	door_periodic_sec = 0;
}

void door_sensor_init(void)
{
	door_apply_state(door_read_pin());
#if DOOR_SENSOR_DEBUG
	sws_printf("doorInit: pin %d open %d zoneSt %02x id %02x zclSt %d\n", gpio_read(GPIO_DOOR) ? 1 : 0, door_open ? 1 : 0, g_zcl_iasZoneAttrs.zoneStatus, g_zcl_iasZoneAttrs.zoneId, g_zcl_iasZoneAttrs.zoneState);
#endif
}

void door_sensor_task(void)
{
	bool open = door_read_pin();

	if(open != door_open) {
		door_handle_pin_edge(open);
	}

	if(zb_isDeviceJoinedNwk()) {
		if(!door_prev_joined) {
			door_handle_join();
		}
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
