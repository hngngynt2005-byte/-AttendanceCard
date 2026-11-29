/***************************************************************************//**
 * @file main.c
 * @brief MPU6050 tilt angles and temperature over USART0.
 *******************************************************************************
 * Copyright 2020 Silicon Laboratories Inc. www.silabs.com
 * Original project subject to Silicon Labs Master Software License Agreement.
 ******************************************************************************/
#include "sl_component_catalog.h"
#include "sl_system_init.h"
#include "app.h"

#if defined(SL_CATALOG_POWER_MANAGER_PRESENT)
#include "sl_power_manager.h"
#endif
#if defined(SL_CATALOG_KERNEL_PRESENT)
#include "sl_system_kernel.h"
#else
#include "sl_system_process_action.h"
#endif

#include "app_log.h"
#include "i2c.h"
#include "mpu6050.h"
#include "sl_sleeptimer.h"
#include "glib.h"
#include "dmd/dmd.h"
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <math.h>

#define READ_PERIOD_MS  1000u

static GLIB_Context_t glib_context;

// Format "<label><value><unit>" where value is in units of 0.01 (e.g. 1234 -> 12.34).
static void formatCentiValue(char *buf, size_t buf_size, const char *label,
                             int32_t centi_value, const char *unit)
{
    const char *sign = (centi_value < 0) ? "-" : "";
    uint32_t magnitude = (centi_value < 0) ? (uint32_t)(-(int64_t)centi_value)
                                           : (uint32_t)centi_value;

    snprintf(buf, buf_size, "%s%s%lu.%02lu%s", label, sign,
             (unsigned long)(magnitude / 100u),
             (unsigned long)(magnitude % 100u), unit);
}

// Log a signed value stored in units of 0.01 over VCOM app_log.
static void logCentiValue(const char *label, int32_t centi_value,
                          const char *unit)
{
    char text[48];
    formatCentiValue(text, sizeof(text), label, centi_value, unit);
    app_log("%s\r\n", text);
}

static bool readTiltAngles(int32_t *angle_x_cdeg, int32_t *angle_y_cdeg)
{
    uint8_t data[6];
    int16_t accel_x, accel_y, accel_z;
    float angle_x, angle_y;
    const float rad_to_deg = 57.2957795f;

    if (angle_x_cdeg == NULL || angle_y_cdeg == NULL) {
        return false;
    }
    if (i2c_read_registers(MPU6050_I2C_ADDRESS, 0x3Bu,
                           data, sizeof(data)) != i2cTransferDone) {
        return false;
    }

    accel_x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    accel_y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    accel_z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    // Tilt angles derived from accelerometer readings.
    angle_x = atan2f((float)accel_y,
                     sqrtf(((float)accel_x * (float)accel_x) +
                           ((float)accel_z * (float)accel_z))) * rad_to_deg;
    angle_y = atan2f(-(float)accel_x,
                     sqrtf(((float)accel_y * (float)accel_y) +
                           ((float)accel_z * (float)accel_z))) * rad_to_deg;

    *angle_x_cdeg = (int32_t)(angle_x * 100.0f);
    *angle_y_cdeg = (int32_t)(angle_y * 100.0f);
    return true;
}

static void logTilt(int32_t angle_x_cdeg, int32_t angle_y_cdeg)
{
    logCentiValue("AngleX: ", angle_x_cdeg, " degree");
    logCentiValue("AngleY: ", angle_y_cdeg, " degree");
}

static void logTemperature(const mpu6050_temperature_t *temperature)
{
    float celsius;
    int32_t centi_celsius;

    if (temperature == NULL) {
        return;
    }
    celsius = temperature->celsius;

    // Round to the nearest 0.01 C, preserving the sign.
    centi_celsius = (int32_t)(celsius * 100.0f);
    logCentiValue("Temperature: ", centi_celsius, " C");
}

static bool lcdInit(void)
{
    if (DMD_init(0) != DMD_OK) {
        return false;
    }
    if (GLIB_contextInit(&glib_context) != GLIB_OK) {
        return false;
    }
    glib_context.backgroundColor = White;
    glib_context.foregroundColor = Black;
    GLIB_setFont(&glib_context, (GLIB_Font_t *)&GLIB_FontNarrow6x8);
    GLIB_clear(&glib_context);
    return true;
}

// Draw "<label><value><unit>" on one LCD line; value in units of 0.01.
static void lcdDrawCenti(uint8_t line, const char *label, int32_t centi_value,
                         const char *unit)
{
    char text[24];

    formatCentiValue(text, sizeof(text), label, centi_value, unit);
    GLIB_drawStringOnLine(&glib_context, text, line, GLIB_ALIGN_LEFT,
                          5, 5, true);
}

static void lcdShow(int32_t temp_centi, int32_t angle_x_cdeg,
                    int32_t angle_y_cdeg)
{
    char text[24];

    GLIB_clear(&glib_context);
    GLIB_drawStringOnLine(&glib_context, "MPU6050", 0, GLIB_ALIGN_CENTER,
                          0, 5, true);
    lcdDrawCenti(2, "Temp : ", temp_centi, " C");
    lcdDrawCenti(3, "AngleX: ", angle_x_cdeg, " deg");
    lcdDrawCenti(4, "AngleY: ", angle_y_cdeg, " deg");
    snprintf(text, sizeof(text), "Period: %u ms", (unsigned)READ_PERIOD_MS);
    GLIB_drawStringOnLine(&glib_context, text, 6, GLIB_ALIGN_LEFT, 5, 5, true);
    DMD_updateDisplay();
}

static void logAccel(const mpu6050_accel_t *accel)
{
    if (accel == NULL) {
        return;
    }

    logCentiValue("AccelX: ",
        (int32_t)(accel->x_accel * 100.0f), " g");

    logCentiValue("AccelY: ",
        (int32_t)(accel->y_accel * 100.0f), " g");

    logCentiValue("AccelZ: ",
        (int32_t)(accel->z_accel * 100.0f), " g");
}

int main(void)
{
    sl_system_init();
    app_init();

#if defined(SL_CATALOG_KERNEL_PRESENT)
    sl_system_kernel_start();
#else
    bool sensor_ready;
    int32_t angle_x_cdeg = 0;
    int32_t angle_y_cdeg = 0;
    mpu6050_temperature_t temperature = {0};
    mpu6050_accel_t accel = {0};
    uint32_t last_read_tick;
    const uint32_t read_period_ticks = sl_sleeptimer_ms_to_tick(READ_PERIOD_MS);
    bool lcd_ready;

    // VCOM UART (USART0) is initialized by sl_system_init() via iostream_usart + app_log.
    lcd_ready = lcdInit();
    if (!lcd_ready) {
        app_log("LCD initialization failed\r\n");
    }

    app_log("Initializing MPU6050 at 0x68...\r\n");
    sensor_ready = mpu6050_init();
    if (sensor_ready) {
        app_log("MPU6050 Ready\r\n\r\n");
    } else {
        app_log("MPU6050 initialization failed - check address/wiring\r\n");
    }

    last_read_tick = sl_sleeptimer_get_tick_count();
    while (1) {
        sl_system_process_action();
        app_process_action();

        uint32_t now = sl_sleeptimer_get_tick_count();
        if ((uint32_t)(now - last_read_tick) >= read_period_ticks) {
            last_read_tick = now;
            if (sensor_ready) {
                // Read TiltAngles
                if (readTiltAngles(&angle_x_cdeg, &angle_y_cdeg)) {
                    logTilt(angle_x_cdeg, angle_y_cdeg);
                    app_log("\r\n");
                } else {
                    app_log("MPU6050 TiltAngles read failed\r\n");
                }
                // Read Temperature
                if (mpu6050_read_temperature(&temperature)) {
                    logTemperature(&temperature);
                    app_log("\r\n");
                    if (lcd_ready) {
                        lcdShow((int32_t)(temperature.celsius * 100.0f),
                                angle_x_cdeg, angle_y_cdeg);
                    }
                } else {
                    app_log("MPU6050 temperature read failed\r\n");
                }

                // Read Accelerometer X, Y, Z
                if (mpu6050_read_accel(&accel)) {
                    logAccel(&accel);
                    app_log("\r\n");
                } else {
                    app_log("MPU6050 accelerometer read failed\r\n");
                }
            } else {
                app_log("MPU6050 unavailable\r\n");
            }
        }

#if defined(SL_CATALOG_POWER_MANAGER_PRESENT)
        sl_power_manager_sleep();
#endif
    }
#endif
}
