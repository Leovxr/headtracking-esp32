// ===============================================================
// ESP32 DEVKIT TRANSMISOR
// SOLO MPU6050 + ESP-NOW   (sin magnetómetro)
//
// - Pitch: filtro complementario (acelerómetro + giroscopio X)
// - Yaw:   integración del giroscopio Z
//          + zona muerta anti-ruido
//          + recentrado automático suave anti-drift
//
// Rango de yaw ampliado a +-90 (hombro a hombro).
// SIGNO_YAW = -1 (yaw invertido).
// ===============================================================

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_MPU6050.h>

// ===============================================================
// MAC DE LA ESP32-CAM RECEPTORA
// ===============================================================

uint8_t macReceptora[] = {0xA4, 0xCF, 0x12, 0x76, 0x0F, 0x4C};

// ===============================================================
// SENSOR
// ===============================================================

Adafruit_MPU6050 mpu;

// ===============================================================
// PAQUETE ESP-NOW
// Debe ser igual en transmisor y receptor
// ===============================================================

typedef struct struct_message {
  float pitch;
  float yaw;
} struct_message;

struct_message datosEnviados;
esp_now_peer_info_t peerInfo;

// ===============================================================
// AJUSTES PRINCIPALES
// ===============================================================

// Límites humanos aproximados
const float LIMITE_PITCH = 45.0;
const float LIMITE_YAW   = 90.0;   // ampliado de 60 a 90 (hombro a hombro)

// Filtro de pitch (complementario)
const float ALFA_PITCH = 0.96;

// --- YAW (giroscopio) ---

// Velocidad de giro (deg/s) por debajo de la cual se considera
// "quieto" y NO se integra (mata el drift cuando no te mueves).
const float UMBRAL_QUIETO_YAW = 1.5; // grados/segundo

// Recentrado automático: cuando estás quieto, el yaw vuelve
// lentamente a 0. Más alto = vuelve más rápido al centro.
// Pon 0.0 si NO quieres recentrado automático.
const float RECENTRADO_YAW = 0.5; // grados/segundo hacia 0

// Zonas muertas pequeñas en la salida
const float ZONA_MUERTA_PITCH = 1.0;
const float ZONA_MUERTA_YAW   = 1.0;

// Cambia a -1 si el pitch se mueve al revés
const int SIGNO_PITCH = 1;

// Cambia a -1 si el yaw se mueve al revés
const int SIGNO_YAW = -1;

// ===============================================================
// VARIABLES DE ESTADO
// ===============================================================

unsigned long tiempoAnterior = 0;
unsigned long temporizadorSerial = 0;

float pitchInicial = 0.0;
float pitchAbsFiltrado = 0.0;

float yawIntegrado = 0.0;   // ángulo de yaw acumulado
float biasGyroZ = 0.0;      // offset del giro Z en reposo

volatile bool ultimoEnvioOK = false;

// ===============================================================
// FUNCIONES AUXILIARES
// ===============================================================

float calcularPitchAcc(sensors_event_t &a) {
  float ax = a.acceleration.x;
  float ay = a.acceleration.y;
  float az = a.acceleration.z;

  float pitch = atan2(ay, sqrt(ax * ax + az * az)) * 180.0 / PI;
  return SIGNO_PITCH * pitch;
}

float calcularGyroPitch(sensors_event_t &g) {
  // Giro de pitch con giroscopio eje X.
  float gyroPitch = g.gyro.x * 180.0 / PI;
  return SIGNO_PITCH * gyroPitch;
}

float calcularGyroYaw(sensors_event_t &g) {
  // Giro de yaw con giroscopio eje Z.
  float gyroYaw = g.gyro.z * 180.0 / PI;
  return SIGNO_YAW * gyroYaw;
}

// ===============================================================
// CALLBACK ESP-NOW
// ===============================================================

void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {
  ultimoEnvioOK = (status == ESP_NOW_SEND_SUCCESS);
}

// ===============================================================
// SETUP
// ===============================================================

void setup() {
  Serial.begin(115200);
  delay(500);

  Wire.begin();

  Serial.println();
  Serial.println("+-------------------------------------------------+");
  Serial.println("|     ESP32 DEVKIT TRANSMISOR PAN-TILT            |");
  Serial.println("|     SOLO MPU6050 (yaw por giroscopio)          |");
  Serial.println("+-------------------------------------------------+");

  // =============================================================
  // MPU6050
  // =============================================================

  Serial.print("[INIT] MPU6050... ");

  if (!mpu.begin()) {
    Serial.println("FALLO");
    Serial.println("Revisa SDA, SCL, VCC y GND del MPU6050.");
    while (true) {
      delay(1000);
    }
  }

  Serial.println("OK");

  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  // =============================================================
  // ESP-NOW
  // =============================================================

  Serial.print("[INIT] ESP-NOW... ");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) {
    Serial.println("FALLO");
    while (true) {
      delay(1000);
    }
  }

  esp_now_register_send_cb(OnDataSent);

  memset(&peerInfo, 0, sizeof(peerInfo));
  memcpy(peerInfo.peer_addr, macReceptora, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;

  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("FALLO agregando receptor");
    while (true) {
      delay(1000);
    }
  }

  Serial.println("OK");

  // =============================================================
  // CALIBRACIÓN INICIAL
  // Mide el pitch inicial y el bias del giroscopio Z (reposo).
  // =============================================================

  Serial.println();
  Serial.println("[CALIBRACION] Mantén el sensor TOTALMENTE QUIETO.");
  Serial.println("[CALIBRACION] No lo muevas durante este proceso.");
  delay(1500);

  float sumaPitch = 0.0;
  float sumaGyroZ = 0.0;

  for (int i = 0; i < 100; i++) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    sumaPitch += calcularPitchAcc(a);
    sumaGyroZ += g.gyro.z * 180.0 / PI; // sin signo, es el bias crudo

    delay(10);
  }

  pitchInicial = sumaPitch / 100.0;
  pitchAbsFiltrado = pitchInicial;

  biasGyroZ = sumaGyroZ / 100.0; // deriva en reposo a restar

  yawIntegrado = 0.0;

  tiempoAnterior = millis();
  temporizadorSerial = millis();

  Serial.println("[CALIBRACION] Lista.");
  Serial.print("Pitch inicial: ");
  Serial.println(pitchInicial, 2);
  Serial.print("Bias Gyro Z: ");
  Serial.println(biasGyroZ, 3);

  Serial.println();
  Serial.println("[SISTEMA] Transmisor operativo.");
}

// ===============================================================
// LOOP
// ===============================================================

void loop() {
  unsigned long ahora = millis();

  float dt = (ahora - tiempoAnterior) / 1000.0;
  tiempoAnterior = ahora;

  if (dt <= 0.0 || dt > 0.2) {
    dt = 0.02;
  }

  // =============================================================
  // LEER MPU6050
  // =============================================================

  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  // =============================================================
  // PITCH (filtro complementario)
  // =============================================================

  float pitchAcc = calcularPitchAcc(a);
  float gyroPitch = calcularGyroPitch(g);

  pitchAbsFiltrado =
    ALFA_PITCH * (pitchAbsFiltrado + gyroPitch * dt) +
    (1.0 - ALFA_PITCH) * pitchAcc;

  float pitchFinal = pitchAbsFiltrado - pitchInicial;
  pitchFinal = constrain(pitchFinal, -LIMITE_PITCH, LIMITE_PITCH);

  if (fabs(pitchFinal) < ZONA_MUERTA_PITCH) {
    pitchFinal = 0.0;
  }

  // =============================================================
  // YAW (integración del giroscopio Z)
  // =============================================================

  // Velocidad de yaw corregida por bias
  float velYaw = (g.gyro.z * 180.0 / PI) - biasGyroZ;
  velYaw = SIGNO_YAW * velYaw;

  if (fabs(velYaw) > UMBRAL_QUIETO_YAW) {
    // Te estás moviendo: integrar
    yawIntegrado += velYaw * dt;
  } else {
    // Estás quieto: recentrado suave hacia 0 (anti-drift)
    if (RECENTRADO_YAW > 0.0) {
      if (yawIntegrado > 0.0) {
        yawIntegrado -= RECENTRADO_YAW * dt;
        if (yawIntegrado < 0.0) yawIntegrado = 0.0;
      } else if (yawIntegrado < 0.0) {
        yawIntegrado += RECENTRADO_YAW * dt;
        if (yawIntegrado > 0.0) yawIntegrado = 0.0;
      }
    }
  }

  float yawFinal = constrain(yawIntegrado, -LIMITE_YAW, LIMITE_YAW);

  if (fabs(yawFinal) < ZONA_MUERTA_YAW) {
    yawFinal = 0.0;
  }

  // =============================================================
  // ENVIAR DATOS
  // =============================================================

  datosEnviados.pitch = pitchFinal;
  datosEnviados.yaw = yawFinal;

  esp_err_t resultado = esp_now_send(
    macReceptora,
    (uint8_t *)&datosEnviados,
    sizeof(datosEnviados)
  );

  // =============================================================
  // MONITOR SERIAL
  // =============================================================

  if (ahora - temporizadorSerial >= 200) {
    temporizadorSerial = ahora;

    Serial.print("Pitch: ");
    Serial.print(pitchFinal, 1);

    Serial.print(" | Yaw: ");
    Serial.print(yawFinal, 1);

    Serial.print(" | VelYaw: ");
    Serial.print(velYaw, 1);

    Serial.print(" | ESP-NOW: ");
    if (resultado == ESP_OK) {
      Serial.println(ultimoEnvioOK ? "OK" : "ENVIANDO");
    } else {
      Serial.println("ERROR");
    }
  }

  delay(20);
}