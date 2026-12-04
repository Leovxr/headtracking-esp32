// ===============================================================
// ESP32 DEVKIT TRANSMISOR
// SOLO MPU6050 + ESP-NOW   (sin magnetómetro)
//
// - Pitch: filtro complementario (acelerómetro + giroscopio X)
// - Yaw:   integración del giroscopio Z + anti-drift
// - Rango de yaw +-90. SIGNO_YAW = -1.
// - Botón de recentrado/calibración en D23.
//
// LEDS DE ESTADO:
//   VERDE (D25)    : sistema. Parpadea al iniciar, fijo cuando opera,
//                    apagado si falla el MPU.
//   AMARILLO (D26) : calibración. Encendido fijo mientras calibra,
//                    apagado cuando termina.
//   ROJO (D27)     : enlace ESP-NOW. Apagado = enlace OK,
//                    encendido = se perdió la cam (último envío falló).
//
// CONEXIONES:
//   Cada LED:  GPIO -> resistencia 220-330 ohm -> pata larga(+) LED
//              -> pata corta(-) LED -> GND
//   Botón:     entre D23 y GND (pullup interno, sin resistencia)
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
// PINES
// ===============================================================

const int PIN_BOTON     = 23;  // botón entre D23 y GND
const int PIN_LED_VERDE = 25;  // estado del sistema
const int PIN_LED_AMAR  = 26;  // calibración
const int PIN_LED_ROJO  = 27;  // enlace ESP-NOW

const unsigned long ANTIRREBOTE_MS = 200;
unsigned long ultimoBoton = 0;
int estadoBotonAnterior = HIGH;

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

const float LIMITE_PITCH = 45.0;
const float LIMITE_YAW   = 90.0;   // +-90 (hombro a hombro)

const float ALFA_PITCH = 0.96;

const float UMBRAL_QUIETO_YAW = 1.5; // grados/segundo
const float RECENTRADO_YAW    = 0.5; // grados/segundo hacia 0

const float ZONA_MUERTA_PITCH = 1.0;
const float ZONA_MUERTA_YAW   = 1.0;

const int SIGNO_PITCH = 1;
const int SIGNO_YAW   = -1;

// ===============================================================
// VARIABLES DE ESTADO
// ===============================================================

unsigned long tiempoAnterior = 0;
unsigned long temporizadorSerial = 0;

float pitchInicial = 0.0;
float pitchAbsFiltrado = 0.0;

float yawIntegrado = 0.0;
float biasGyroZ = 0.0;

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
  float gyroPitch = g.gyro.x * 180.0 / PI;
  return SIGNO_PITCH * gyroPitch;
}

// ===============================================================
// CALIBRACIÓN
// Enciende el LED amarillo mientras calibra, lo apaga al terminar.
// ===============================================================

void calibrar(bool verboso) {
  digitalWrite(PIN_LED_AMAR, HIGH); // amarillo ON = calibrando

  if (verboso) {
    Serial.println();
    Serial.println("[CALIBRACION] Mantén el sensor TOTALMENTE QUIETO.");
  }

  float sumaPitch = 0.0;
  float sumaGyroZ = 0.0;

  for (int i = 0; i < 100; i++) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);

    sumaPitch += calcularPitchAcc(a);
    sumaGyroZ += g.gyro.z * 180.0 / PI;

    delay(10);
  }

  pitchInicial = sumaPitch / 100.0;
  pitchAbsFiltrado = pitchInicial;
  biasGyroZ = sumaGyroZ / 100.0;
  yawIntegrado = 0.0;

  tiempoAnterior = millis();

  if (verboso) {
    Serial.println("[CALIBRACION] Lista.");
    Serial.print("Pitch inicial: ");
    Serial.println(pitchInicial, 2);
    Serial.print("Bias Gyro Z: ");
    Serial.println(biasGyroZ, 3);
  }

  digitalWrite(PIN_LED_AMAR, LOW); // amarillo OFF = listo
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

  // ----- Pines -----
  pinMode(PIN_BOTON, INPUT_PULLUP);
  pinMode(PIN_LED_VERDE, OUTPUT);
  pinMode(PIN_LED_AMAR, OUTPUT);
  pinMode(PIN_LED_ROJO, OUTPUT);

  digitalWrite(PIN_LED_VERDE, LOW);
  digitalWrite(PIN_LED_AMAR, LOW);
  digitalWrite(PIN_LED_ROJO, LOW);

  Serial.println();
  Serial.println("+-------------------------------------------------+");
  Serial.println("|     ESP32 DEVKIT TRANSMISOR PAN-TILT            |");
  Serial.println("|     SOLO MPU6050 + 3 LEDs de estado            |");
  Serial.println("+-------------------------------------------------+");

  // =============================================================
  // MPU6050  (verde parpadea durante init)
  // =============================================================

  Serial.print("[INIT] MPU6050... ");

  if (!mpu.begin()) {
    Serial.println("FALLO");
    Serial.println("Revisa SDA, SCL, VCC y GND del MPU6050.");
    // Falla: verde apagado, rojo encendido como alarma
    digitalWrite(PIN_LED_VERDE, LOW);
    digitalWrite(PIN_LED_ROJO, HIGH);
    while (true) {
      delay(1000);
    }
  }

  Serial.println("OK");

  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  // Parpadeo de verde indicando "inicializando"
  for (int i = 0; i < 6; i++) {
    digitalWrite(PIN_LED_VERDE, HIGH);
    delay(120);
    digitalWrite(PIN_LED_VERDE, LOW);
    delay(120);
  }

  // =============================================================
  // ESP-NOW
  // =============================================================

  Serial.print("[INIT] ESP-NOW... ");

  WiFi.mode(WIFI_STA);
  WiFi.disconnect();

  if (esp_now_init() != ESP_OK) {
    Serial.println("FALLO");
    digitalWrite(PIN_LED_VERDE, LOW);
    digitalWrite(PIN_LED_ROJO, HIGH);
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
    digitalWrite(PIN_LED_VERDE, LOW);
    digitalWrite(PIN_LED_ROJO, HIGH);
    while (true) {
      delay(1000);
    }
  }

  Serial.println("OK");

  // =============================================================
  // CALIBRACIÓN INICIAL
  // =============================================================

  Serial.println();
  Serial.println("[CALIBRACION] Mantén el sensor quieto mirando al frente.");
  delay(1500);

  calibrar(true);

  temporizadorSerial = millis();

  // Sistema operativo: verde FIJO
  digitalWrite(PIN_LED_VERDE, HIGH);

  Serial.println();
  Serial.println("[SISTEMA] Transmisor operativo.");
  Serial.println("[INFO] Presiona el boton (D23) para recentrar cuando quieras.");
}

// ===============================================================
// LOOP
// ===============================================================

void loop() {
  unsigned long ahora = millis();

  // =============================================================
  // BOTÓN DE RECENTRADO
  // =============================================================

  int estadoBoton = digitalRead(PIN_BOTON);

  if (estadoBotonAnterior == HIGH && estadoBoton == LOW &&
      (ahora - ultimoBoton) > ANTIRREBOTE_MS) {

    ultimoBoton = ahora;

    Serial.println();
    Serial.println(">>> [BOTON] Recentrando... mantén quieto un momento.");

    // Centra los servos enviando ceros mientras recalibra
    datosEnviados.pitch = 0.0;
    datosEnviados.yaw = 0.0;
    esp_now_send(macReceptora, (uint8_t *)&datosEnviados, sizeof(datosEnviados));

    calibrar(true); // maneja el LED amarillo internamente

    Serial.println(">>> [BOTON] Recentrado completo.");
  }

  estadoBotonAnterior = estadoBoton;

  // =============================================================
  // DT
  // =============================================================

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
  // PITCH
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
  // YAW
  // =============================================================

  float velYaw = (g.gyro.z * 180.0 / PI) - biasGyroZ;
  velYaw = SIGNO_YAW * velYaw;

  if (fabs(velYaw) > UMBRAL_QUIETO_YAW) {
    yawIntegrado += velYaw * dt;
  } else {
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
  // LED ROJO: estado del enlace ESP-NOW
  // Apagado = enlace OK. Encendido = se perdió la cam.
  // =============================================================

  if (resultado == ESP_OK && ultimoEnvioOK) {
    digitalWrite(PIN_LED_ROJO, LOW);   // enlace bien
  } else {
    digitalWrite(PIN_LED_ROJO, HIGH);  // sin enlace
  }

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