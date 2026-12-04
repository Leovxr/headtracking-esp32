// ===============================================================
// ESP32-CAM RECEPTOR
// ESP-NOW + 2 SERVOS
// Compatible con el DevKit (solo MPU, yaw por giroscopio)
// Rango de yaw ampliado a +-90 (hombro a hombro)
// ===============================================================

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <ESP32Servo.h>

#if __has_include(<esp_arduino_version.h>)
  #include <esp_arduino_version.h>
#endif

// ===============================================================
// PINES ORIGINALES
// ===============================================================

const int pinServoArribaAbajo = 14; // Pitch / Tilt
const int pinServoIzqDer      = 13; // Yaw / Pan

Servo servoTilt;
Servo servoPan;

// ===============================================================
// PAQUETE ESP-NOW
// Debe ser igual al transmisor
// ===============================================================

typedef struct struct_message {
  float pitch;
  float yaw;
} struct_message;

struct_message datosRecibidos;

// ===============================================================
// VARIABLES DE SERVO
// ===============================================================

float metaTilt = 90.0;
float metaPan  = 90.0;

float actualTilt = 90.0;
float actualPan  = 90.0;

// ===============================================================
// AJUSTES DE MOVIMIENTO
// ===============================================================

// Rango humano útil
const float PITCH_MIN = -45.0;
const float PITCH_MAX =  45.0;

// Yaw ampliado a +-90 (debe coincidir con LIMITE_YAW del devkit)
const float YAW_MIN = -90.0;
const float YAW_MAX =  90.0;

const float SERVO_MIN = 0.0;
const float SERVO_MAX = 180.0;
const float SERVO_CENTRO = 90.0;

// Zona muerta pequeña
const float ZONA_MUERTA_PITCH = 1.0;
const float ZONA_MUERTA_YAW   = 1.0;

// Velocidad de respuesta
// Más alto = más rápido
const float SUAVIZADO_TILT = 0.20;
const float SUAVIZADO_PAN  = 0.25;

// Cambia si se mueve al revés
const bool INVERTIR_TILT = false;
const bool INVERTIR_PAN  = true;

unsigned long temporizadorSerial = 0;

// ===============================================================
// FUNCIONES
// ===============================================================

float mapFloat(float x, float in_min, float in_max, float out_min, float out_max) {
  return (x - in_min) * (out_max - out_min) / (in_max - in_min) + out_min;
}

bool datoValido(float valor) {
  return !isnan(valor) && !isinf(valor);
}

// ===============================================================
// PROCESAR DATOS
// ===============================================================

void procesarDatos(const uint8_t *incomingData, int len) {
  if (len != sizeof(datosRecibidos)) {
    Serial.println("[ESP-NOW] Paquete con tamaño incorrecto");
    return;
  }

  memcpy(&datosRecibidos, incomingData, sizeof(datosRecibidos));

  if (!datoValido(datosRecibidos.pitch) || !datoValido(datosRecibidos.yaw)) {
    Serial.println("[ESP-NOW] Dato inválido");
    return;
  }

  // =============================================================
  // PITCH / TILT
  // =============================================================

  float pitchUsado = constrain(datosRecibidos.pitch, PITCH_MIN, PITCH_MAX);

  if (fabs(pitchUsado) < ZONA_MUERTA_PITCH) {
    pitchUsado = 0.0;
  }

  float calcTilt;

  if (INVERTIR_TILT) {
    calcTilt = mapFloat(pitchUsado, PITCH_MIN, PITCH_MAX, SERVO_MAX, SERVO_MIN);
  } else {
    calcTilt = mapFloat(pitchUsado, PITCH_MIN, PITCH_MAX, SERVO_MIN, SERVO_MAX);
  }

  metaTilt = constrain(calcTilt, SERVO_MIN, SERVO_MAX);

  // =============================================================
  // YAW / PAN
  // =============================================================

  float yawUsado = constrain(datosRecibidos.yaw, YAW_MIN, YAW_MAX);

  if (fabs(yawUsado) < ZONA_MUERTA_YAW) {
    yawUsado = 0.0;
  }

  float calcPan;

  if (INVERTIR_PAN) {
    calcPan = mapFloat(yawUsado, YAW_MIN, YAW_MAX, SERVO_MAX, SERVO_MIN);
  } else {
    calcPan = mapFloat(yawUsado, YAW_MIN, YAW_MAX, SERVO_MIN, SERVO_MAX);
  }

  metaPan = constrain(calcPan, SERVO_MIN, SERVO_MAX);
}

// ===============================================================
// CALLBACK ESP-NOW
// Compatible con Arduino ESP32 v2 y v3
// ===============================================================

#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3

void OnDataRecv(const esp_now_recv_info_t *info, const uint8_t *incomingData, int len) {
  procesarDatos(incomingData, len);
}

#else

void OnDataRecv(const uint8_t *mac, const uint8_t *incomingData, int len) {
  procesarDatos(incomingData, len);
}

#endif

// ===============================================================
// SETUP
// ===============================================================

void setup() {
  Serial.begin(115200);
  delay(500);

  Serial.println();
  Serial.println("+-------------------------------------------------+");
  Serial.println("|        ESP32-CAM RECEPTOR PAN-TILT              |");
  Serial.println("|        GPIO14 = PITCH | GPIO13 = YAW            |");
  Serial.println("+-------------------------------------------------+");

  // =============================================================
  // SERVOS
  // =============================================================

  servoTilt.setPeriodHertz(50);
  servoPan.setPeriodHertz(50);

  servoTilt.attach(pinServoArribaAbajo, 500, 2400);
  servoPan.attach(pinServoIzqDer, 500, 2400);

  actualTilt = SERVO_CENTRO;
  actualPan  = SERVO_CENTRO;

  metaTilt = SERVO_CENTRO;
  metaPan  = SERVO_CENTRO;

  servoTilt.write(90);
  servoPan.write(90);

  delay(1000);

  // =============================================================
  // ESP-NOW
  // =============================================================

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  Serial.print("[INIT] ESP-NOW... ");

  if (esp_now_init() != ESP_OK) {
    Serial.println("FALLO");
    while (true) {
      delay(1000);
    }
  }

  esp_now_register_recv_cb(OnDataRecv);

  Serial.println("OK");
  Serial.println("[SISTEMA] Receptor operativo.");
}

// ===============================================================
// LOOP
// ===============================================================

void loop() {
  // Suavizado de movimiento
  actualTilt = actualTilt + SUAVIZADO_TILT * (metaTilt - actualTilt);
  actualPan  = actualPan  + SUAVIZADO_PAN  * (metaPan  - actualPan);

  actualTilt = constrain(actualTilt, SERVO_MIN, SERVO_MAX);
  actualPan  = constrain(actualPan,  SERVO_MIN, SERVO_MAX);

  servoTilt.write((int)round(actualTilt));
  servoPan.write((int)round(actualPan));

  // Monitor serial
  if (millis() - temporizadorSerial >= 300) {
    temporizadorSerial = millis();

    Serial.print("Pitch recibido: ");
    Serial.print(datosRecibidos.pitch, 1);

    Serial.print(" | Yaw recibido: ");
    Serial.print(datosRecibidos.yaw, 1);

    Serial.print(" | Servo Tilt: ");
    Serial.print(actualTilt, 1);

    Serial.print(" | Servo Pan: ");
    Serial.println(actualPan, 1);
  }

  delay(15);
}