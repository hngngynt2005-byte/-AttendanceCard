
#include "mpu6050.h"

#include "i2c.h"
#include "sl_sleeptimer.h"


#define MPU6050_REG_SMPLRT_DIV     0x19u
#define MPU6050_REG_CONFIG         0x1Au
#define MPU6050_REG_GYRO_CONFIG    0x1Bu
#define MPU6050_REG_ACCEL_CONFIG   0x1Cu

#define MPU6050_REG_PWR_MGMT_1     0x6Bu
#define MPU6050_REG_WHO_AM_I       0x75u
#define MPU6050_WHO_AM_I_VALUE     0x68u

// Register for Gyroscope Measurements
#define MPU6050_REG_GYRO_XOUT_H    0x43u

// Register for Temperature Measurements
#define MPU6050_REG_TEMP_OUT_H     0x41u

// Register for Accelerometer Measurements
#define MPU6050_REG_ACCEL_XOUT_H   0x3Bu

/* Parameter for Gyroscope sensitivity: +-250 dps -> 131 LSB/(dps) */
#define MPU6050_GYRO_SENSITIVITY   131.0f

/* Parameter for Accelerometer sensitivity: +-2 g -> 16384 LSB/g */
#define MPU6050_ACCEL_SENSITIVITY  16384.0f


/* Write data into MPU-6050 register */
static bool write_register(uint8_t reg, uint8_t value)
{
    return i2c_write_register(
        MPU6050_I2C_ADDRESS, reg, value
    ) == i2cTransferDone;
}

/* MPU-6050 Initialization */
bool mpu6050_init(void)
{
    uint8_t who_am_i = 0;

    // STEP 1: Read Device ID
    if (i2c_read_registers(MPU6050_I2C_ADDRESS, MPU6050_REG_WHO_AM_I,
                           &who_am_i, 1) != i2cTransferDone ||
        who_am_i != MPU6050_WHO_AM_I_VALUE) {
        return false;
    }

    // STEP 2: Reset MPU-6050 (PWR_MGMT_1.DEVICE_RESET = 1)
    if (!write_register(MPU6050_REG_PWR_MGMT_1, 0x80u)) {
        return false;
    }
    sl_sleeptimer_delay_millisecond(100);

    // STEP 3: Wake up and select Internal Clock
    // SLEEP = 0, CLKSEL = 1 (PLL with X axis gyroscope reference)
    if (!write_register(MPU6050_REG_PWR_MGMT_1, 0x01u)) {
        return false;
    }
    sl_sleeptimer_delay_millisecond(100);

    // STEP 4: Configure Digital Low-Pass Filter
    // DLPF_CFG = 3 -> accel 44 Hz, gyro 42 Hz, gyro output rate 1 kHz
    if (!write_register(MPU6050_REG_CONFIG, 0x03u)) {
        return false;
    }

    // STEP 5: Configure Sample Rate
    // Sample rate = 1 kHz / (1 + 7) = 125 Hz
    if (!write_register(MPU6050_REG_SMPLRT_DIV, 0x07u)) {
        return false;
    }

    // STEP 6: Configure Gyroscope: FS_SEL = 0 -> +-250 dps
    if (!write_register(MPU6050_REG_GYRO_CONFIG, 0x00u)) {
        return false;
    }

    // STEP 7: Configure Accelerometer: AFS_SEL = 0 -> +-2 g
    if (!write_register(MPU6050_REG_ACCEL_CONFIG, 0x00u)) {
        return false;
    }

    sl_sleeptimer_delay_millisecond(10);
    return true;
}



/* Read Gyroscope X, Y, Z and convert to dps */
bool mpu6050_read_gyro(mpu6050_gyro_t *gyro)
{
    uint8_t data[6];

    int16_t raw_x;
    int16_t raw_y;
    int16_t raw_z;

    if (gyro == NULL ||
        i2c_read_registers(
            MPU6050_I2C_ADDRESS,
            MPU6050_REG_GYRO_XOUT_H,
            data,
            sizeof(data)
        ) != i2cTransferDone) {
        return false;
    }

    // Combine MSB and LSB
    raw_x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    raw_y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    raw_z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    // Convert raw data to angular velocity
    gyro->x_gyro = (float)raw_x / MPU6050_GYRO_SENSITIVITY;
    gyro->y_gyro = (float)raw_y / MPU6050_GYRO_SENSITIVITY;
    gyro->z_gyro = (float)raw_z / MPU6050_GYRO_SENSITIVITY;

    return true;
}




/* Read Temperature and convert to Celsius */
bool mpu6050_read_temperature(mpu6050_temperature_t *temp)
{
    uint8_t data[2];

    if (temp == NULL ||
        i2c_read_registers(
            MPU6050_I2C_ADDRESS,
            MPU6050_REG_TEMP_OUT_H,
            data,
            sizeof(data)
        ) != i2cTransferDone) {
        return false;
    }

    // Combine MSB and LSB
    temp->raw = (int16_t)(((uint16_t)data[0] << 8) | data[1]);

    // Convert raw data to Celsius
    temp->celsius = ((float)temp->raw / 340.0f) + 36.53f;

    return true;
}


/* Read Accelerometer X, Y, Z and convert to g */
bool mpu6050_read_accel(mpu6050_accel_t *accel)
{
    uint8_t data[6];

    int16_t raw_x;
    int16_t raw_y;
    int16_t raw_z;

    if (accel == NULL ||
        i2c_read_registers(
            MPU6050_I2C_ADDRESS,
            MPU6050_REG_ACCEL_XOUT_H,
            data,
            sizeof(data)
        ) != i2cTransferDone) {
        return false;
    }

    // Combine MSB and LSB
    raw_x = (int16_t)(((uint16_t)data[0] << 8) | data[1]);
    raw_y = (int16_t)(((uint16_t)data[2] << 8) | data[3]);
    raw_z = (int16_t)(((uint16_t)data[4] << 8) | data[5]);

    // Convert raw data to acceleration in g
    accel->x_accel = (float)raw_x / MPU6050_ACCEL_SENSITIVITY;
    accel->y_accel = (float)raw_y / MPU6050_ACCEL_SENSITIVITY;
    accel->z_accel = (float)raw_z / MPU6050_ACCEL_SENSITIVITY;

    return true;
}

