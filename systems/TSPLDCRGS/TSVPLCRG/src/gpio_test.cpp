/** 
 * ------------------------------------------------------
 * XEun-0 2026 https://github.com/XEun-0/XE_Talos
 * ------------------------------------------------------
 */

#include <Arduino.h>
#include <Wire.h>

// ==================================================
// GPIO CONFIGURATION
// ==================================================

// Motor 1
#define MOTOR1_PUL 5
#define MOTOR1_DIR 6
#define MOTOR1_ENA 7

// Motor 2
#define MOTOR2_PUL 10
#define MOTOR2_DIR 11
#define MOTOR2_ENA 12

// Encoder 1
#define ENCODER1_SDA 8
#define ENCODER1_SCL 9

// Encoder 2
#define ENCODER2_SDA 17
#define ENCODER2_SCL 16

#define AS5600_ADDR 0x36

// ==================================================
// I2C BUS CONFIGURATION
// ==================================================

TwoWire I2C_1 = TwoWire(0);
TwoWire I2C_2 = TwoWire(1);

// ==================================================
// MOTOR CONFIGURATION
// ==================================================

static constexpr uint32_t TEST_STEPS = 400;
static constexpr uint32_t STEP_INTERVAL_US = 2000;
static constexpr uint32_t PULSE_WIDTH_US = 10;

static constexpr uint8_t ENABLE_LEVEL = LOW;

static constexpr uint8_t DIR_FORWARD = HIGH;
static constexpr uint8_t DIR_REVERSE = LOW;

static constexpr bool STEP_ACTIVE_HIGH = true;

// ==================================================
// MOTOR STATE
// ==================================================

struct MotorState
{
    uint8_t pulPin;
    uint8_t dirPin;
    uint8_t enaPin;

    uint32_t stepsRemaining = 0;
    uint32_t completedSteps = 0;

    uint32_t lastStepTime = 0;
    uint32_t pulseStartTime = 0;

    bool motorMoving = false;
    bool pulseActive = false;

    uint8_t currentDirection = DIR_FORWARD;

    const char *name;
};

// Motor instances
MotorState motor1 =
{
    MOTOR1_PUL,
    MOTOR1_DIR,
    MOTOR1_ENA,
    0, 0, 0, 0,
    false, false,
    DIR_FORWARD,
    "MOTOR 1"
};

MotorState motor2 =
{
    MOTOR2_PUL,
    MOTOR2_DIR,
    MOTOR2_ENA,
    0, 0, 0, 0,
    false, false,
    DIR_FORWARD,
    "MOTOR 2"
};

// ==================================================
// ENCODER STATE
// ==================================================

struct EncoderState
{
    TwoWire *bus;
    const char *name;
};

EncoderState encoder1 = { &I2C_1, "ENCODER 1" };
EncoderState encoder2 = { &I2C_2, "ENCODER 2" };

// ==================================================
// ENCODER FUNCTIONS
// ==================================================

bool readEncoder(EncoderState &encoder, uint16_t &angle)
{
    TwoWire *bus = encoder.bus;

    bus->beginTransmission(AS5600_ADDR);
    bus->write(0x0C);

    if (bus->endTransmission() != 0)
        return false;

    if (bus->requestFrom(AS5600_ADDR, (uint8_t)2) != 2)
        return false;

    uint16_t high = bus->read();
    uint16_t low = bus->read();

    angle = ((high << 8) | low) & 0x0FFF;

    return true;
}

void printEncoder(EncoderState &encoder)
{
    uint16_t raw;

    if (!readEncoder(encoder, raw))
    {
        Serial.printf("[%s] Communication failed\n",
                      encoder.name);
        return;
    }

    float degrees = raw * 360.0f / 4096.0f;

    Serial.printf(
        "[%s] Raw: %u | Angle: %.2f degrees\n",
        encoder.name,
        raw,
        degrees
    );
}

void printAllEncoders()
{
    printEncoder(encoder1);
    printEncoder(encoder2);
}

// ==================================================
// MOTOR CONTROL
// ==================================================

void enableMotor(MotorState &motor)
{
    digitalWrite(motor.enaPin, ENABLE_LEVEL);

    Serial.printf("[%s] Enabled\n", motor.name);
}

void disableMotor(MotorState &motor)
{
    digitalWrite(motor.enaPin, !ENABLE_LEVEL);

    Serial.printf("[%s] Disabled\n", motor.name);
}

void setStepIdle(MotorState &motor)
{
    digitalWrite(
        motor.pulPin,
        STEP_ACTIVE_HIGH ? LOW : HIGH
    );
}

void startMotor(MotorState &motor,
                uint32_t steps,
                uint8_t direction)
{
    if (motor.motorMoving)
    {
        Serial.printf("[%s] Already moving\n", motor.name);
        return;
    }

    if (steps == 0)
        return;

    enableMotor(motor);

    setStepIdle(motor);

    digitalWrite(motor.dirPin, direction);

    delayMicroseconds(100);

    motor.stepsRemaining = steps;
    motor.completedSteps = 0;

    motor.currentDirection = direction;

    motor.pulseActive = false;
    motor.motorMoving = true;

    motor.lastStepTime = micros();

    Serial.printf(
        "[%s] Starting %lu steps | DIR=%s\n",
        motor.name,
        (unsigned long)steps,
        direction == DIR_FORWARD ? "FORWARD" : "REVERSE"
    );
}

void stopMotor(MotorState &motor)
{
    motor.motorMoving = false;
    motor.pulseActive = false;
    motor.stepsRemaining = 0;

    setStepIdle(motor);

    Serial.printf("[%s] Stopped\n", motor.name);
}

// ==================================================
// NON-BLOCKING MOTOR UPDATE
// ==================================================

void updateMotor(MotorState &motor)
{
    if (!motor.motorMoving)
        return;

    uint32_t now = micros();

    // Finish active pulse
    if (motor.pulseActive)
    {
        if ((uint32_t)(now - motor.pulseStartTime) >=
            PULSE_WIDTH_US)
        {
            setStepIdle(motor);

            motor.pulseActive = false;

            if (motor.stepsRemaining > 0)
                motor.stepsRemaining--;

            motor.completedSteps++;

            if (motor.stepsRemaining == 0)
            {
                motor.motorMoving = false;

                Serial.printf(
                    "[%s] Complete. Generated %lu pulses\n",
                    motor.name,
                    (unsigned long)motor.completedSteps
                );

                if (&motor == &motor1)
                    printEncoder(encoder1);
                else
                    printEncoder(encoder2);
            }
        }

        return;
    }

    // Generate next pulse
    if ((uint32_t)(now - motor.lastStepTime) >=
        STEP_INTERVAL_US)
    {
        digitalWrite(
            motor.pulPin,
            STEP_ACTIVE_HIGH ? HIGH : LOW
        );

        motor.pulseActive = true;
        motor.pulseStartTime = now;
        motor.lastStepTime = now;
    }
}

void updateAllMotors()
{
    updateMotor(motor1);
    updateMotor(motor2);
}

// ==================================================
// MANUAL PULSE TEST
// ==================================================

void manualPulseTest(MotorState &motor)
{
    if (motor.motorMoving)
    {
        Serial.printf(
            "[%s] Stop motor before manual pulse test\n",
            motor.name
        );
        return;
    }

    enableMotor(motor);

    setStepIdle(motor);

    Serial.printf(
        "[%s] Generating 10 manual pulses\n",
        motor.name
    );

    for (int i = 0; i < 10; i++)
    {
        digitalWrite(
            motor.pulPin,
            STEP_ACTIVE_HIGH ? HIGH : LOW
        );

        delayMicroseconds(100);

        setStepIdle(motor);

        delay(10);
    }

    Serial.printf("[%s] 10 pulses generated\n", motor.name);
}

// ==================================================
// SERIAL COMMANDS
// ==================================================

void printHelp()
{
    Serial.println();
    Serial.println("========== DUAL MOTOR COMMANDS ==========");

    Serial.println("MOTOR 1:");
    Serial.println("f - Forward 400 steps");
    Serial.println("r - Reverse 400 steps");
    Serial.println("1 - Forward 100 steps");
    Serial.println("2 - Reverse 100 steps");
    Serial.println("p - Manual pulse test");
    Serial.println("e - Enable");
    Serial.println("d - Disable");
    Serial.println("s - Read encoder");

    Serial.println("-----------------------------------------");

    Serial.println("MOTOR 2:");
    Serial.println("g - Forward 400 steps");
    Serial.println("h - Reverse 400 steps");
    Serial.println("3 - Forward 100 steps");
    Serial.println("4 - Reverse 100 steps");
    Serial.println("q - Manual pulse test");
    Serial.println("w - Enable");
    Serial.println("v - Disable");
    Serial.println("t - Read encoder");

    Serial.println("-----------------------------------------");

    Serial.println("BOTH MOTORS:");
    Serial.println("b - Both forward 400 steps");
    Serial.println("n - Both reverse 400 steps");
    Serial.println("a - Read both encoders");
    Serial.println("x - Stop both motors");
    Serial.println("? - Show commands");

    Serial.println("=========================================");
    Serial.println();
}

void handleSerial()
{
    if (!Serial.available())
        return;

    char command = Serial.read();

    switch (command)
    {
        // Motor 1
        case 'f':
            startMotor(motor1, TEST_STEPS, DIR_FORWARD);
            break;

        case 'r':
            startMotor(motor1, TEST_STEPS, DIR_REVERSE);
            break;

        case '1':
            startMotor(motor1, 100, DIR_FORWARD);
            break;

        case '2':
            startMotor(motor1, 100, DIR_REVERSE);
            break;

        case 'p':
            manualPulseTest(motor1);
            break;

        case 'e':
            enableMotor(motor1);
            break;

        case 'd':
            disableMotor(motor1);
            break;

        case 's':
            printEncoder(encoder1);
            break;

        // Motor 2
        case 'g':
            startMotor(motor2, TEST_STEPS, DIR_FORWARD);
            break;

        case 'h':
            startMotor(motor2, TEST_STEPS, DIR_REVERSE);
            break;

        case '3':
            startMotor(motor2, 100, DIR_FORWARD);
            break;

        case '4':
            startMotor(motor2, 100, DIR_REVERSE);
            break;

        case 'q':
            manualPulseTest(motor2);
            break;

        case 'w':
            enableMotor(motor2);
            break;

        case 'v':
            disableMotor(motor2);
            break;

        case 't':
            printEncoder(encoder2);
            break;

        // Both motors
        case 'b':
            startMotor(motor1, TEST_STEPS, DIR_FORWARD);
            startMotor(motor2, TEST_STEPS, DIR_FORWARD);
            break;

        case 'n':
            startMotor(motor1, TEST_STEPS, DIR_REVERSE);
            startMotor(motor2, TEST_STEPS, DIR_REVERSE);
            break;

        case 'a':
            printAllEncoders();
            break;

        case 'x':
            stopMotor(motor1);
            stopMotor(motor2);
            break;

        case '?':
            printHelp();
            break;

        default:
            break;
    }
}

// ==================================================
// SETUP
// ==================================================

void setup()
{
    Serial.begin(115200);
    delay(2000);

    Serial.println();
    Serial.println("================================");
    Serial.println(" ESP32-S3 DUAL STEPPER TEST");
    Serial.println("================================");

    // Motor 1 GPIO
    pinMode(MOTOR1_PUL, OUTPUT);
    pinMode(MOTOR1_DIR, OUTPUT);
    pinMode(MOTOR1_ENA, OUTPUT);

    // Motor 2 GPIO
    pinMode(MOTOR2_PUL, OUTPUT);
    pinMode(MOTOR2_DIR, OUTPUT);
    pinMode(MOTOR2_ENA, OUTPUT);

    setStepIdle(motor1);
    setStepIdle(motor2);

    digitalWrite(MOTOR1_DIR, DIR_FORWARD);
    digitalWrite(MOTOR2_DIR, DIR_FORWARD);

    disableMotor(motor1);
    disableMotor(motor2);

    Serial.println("[SYSTEM] GPIO initialized");

    // Initialize independent I2C buses
    I2C_1.begin(ENCODER1_SDA, ENCODER1_SCL);
    I2C_2.begin(ENCODER2_SDA, ENCODER2_SCL);

    Serial.println("[SYSTEM] I2C buses initialized");

    printAllEncoders();

    printHelp();

    Serial.println("[SYSTEM] Ready");
}

// ==================================================
// MAIN LOOP
// ==================================================

void loop()
{
    updateAllMotors();

    handleSerial();

    static uint32_t lastHeartbeat = 0;

    if ((uint32_t)(millis() - lastHeartbeat) >= 2000)
    {
        lastHeartbeat = millis();

        Serial.printf(
            "[HEARTBEAT] M1: %s | Remaining: %lu | Completed: %lu"
            " || M2: %s | Remaining: %lu | Completed: %lu\n",

            motor1.motorMoving ? "MOVING" : "IDLE",
            (unsigned long)motor1.stepsRemaining,
            (unsigned long)motor1.completedSteps,

            motor2.motorMoving ? "MOVING" : "IDLE",
            (unsigned long)motor2.stepsRemaining,
            (unsigned long)motor2.completedSteps
        );
    }
}
