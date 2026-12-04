//version 1.0.0
#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_MPU6050.h>
#include <Adafruit_HMC5883_U.h>

// Dirección MAC física de la ESP32-CAM receptora
uint8_t macReceptora[] = {0xA4, 0xCF, 0x12, 0x76, 0x0F, 0x4C};

Adafruit_MPU6050 mpu;
Adafruit_HMC5883_Unified mag = Adafruit_HMC5883_Unified(12345);

// Paquete de datos estructurado para transmisión inalámbrica
typedef struct struct_message {
  float pitch; // Inclinación vertical (Arriba / Abajo)
  float yaw;   // Orientación horizontal (Izquierda / Derecha)
} struct_message;

struct_message datosEnviados;
esp_now_peer_info_t peerInfo;

// Variables de temporización y control de muestreo
unsigned long tiempoAnterior = 0;
unsigned long temporizadorMag = 0; 

// Variables de estado espacial
float pitchFiltrado = 0.0;
float yawInicial = 0.0;
float ultimoYawValido = 0.0;

// Callback de confirmación de envío ESP-NOW (Requerido por protocolo)
void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  
  Serial.println("\n+-------------------------------------------------+");
  Serial.println("|     SISTEMA PAN-TILT: TRANSMISOR INERTE         |");
  Serial.println("|          Telemetría ESP-NOW v1.0.0              |");
  Serial.println("+-------------------------------------------------+");
  
  Serial.print("[INIT] Inicializando bus I2C y MPU6050... ");
  if (!mpu.begin()) { 
    Serial.println("FALLO"); 
    while(1); 
  }
  Serial.println("OK");

  Serial.print("[INIT] Inicializando Magnetómetro HMC5883L... ");
  if (!mag.begin()) { 
    Serial.println("FALLO"); 
    while(1); 
  }
  Serial.println("OK");

  // Configuración del protocolo inalámbrico ESP-NOW
  Serial.print("[INIT] Configurando enlace inalámbrico... ");
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("FALLO EN ESP-NOW");
    return;
  }
  esp_now_register_send_cb(OnDataSent);
  
  memcpy(peerInfo.peer_addr, macReceptora, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
  Serial.println("ENLACE ESTABLECIDO");

  // Promediado inicial para capturar el centro de reposo absoluto
  Serial.println("\n[CALIBRACIÓN] Capturando centro espacial absoluta...");
  Serial.println("[CALIBRACIÓN] ¡Mantener el soporte inmóvil apuntando al frente!");
  delay(1200);

  float sumaP = 0, sumSinYaw = 0, sumCosYaw = 0;

  for(int i = 0; i < 20; i++) {
    sensors_event_t a, g, temp, m;
    mpu.getEvent(&a, &g, &temp);
    mag.getEvent(&m);

    // Eje Y configurado como vector de inclinación frontal física
    float pRad = atan2(a.acceleration.y, sqrt(a.acceleration.x*a.acceleration.x + a.acceleration.z*a.acceleration.z));
    sumaP += (pRad * 180.0 / PI);

    // Lectura del vector magnético horizontal 2D
    float xH = m.magnetic.x;
    float yH = m.magnetic.y; 
    
    float yawRad = atan2(yH, xH);
    sumSinYaw += sin(yawRad);
    sumCosYaw += cos(yawRad);
    delay(70); 
  }

  pitchFiltrado = sumaP / 20.0;
  yawInicial = atan2(sumSinYaw / 20.0, sumCosYaw / 20.0) * 180.0 / PI;
  if (yawInicial < 0) yawInicial += 360.0;

  tiempoAnterior = millis();
  temporizadorMag = millis();
  
  Serial.println("[CALIBRACIÓN] Centro fijado con éxito.");
  Serial.println("[SISTEMA] Operativo. Transmitiendo telemetría en tiempo real...\n");
}

void loop() {
  unsigned long tiempoActual = millis();
  float dt = (tiempoActual - tiempoAnterior) / 1000.0; 
  tiempoAnterior = tiempoActual;

  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp); 

  // =================================================================
  // 1. CÁLCULO DE PITCH (Filtro Complementario 50Hz)
  // Fusiona la rapidez del giroscopio (98%) con la estabilidad gravitacional (2%)
  // =================================================================
  float pAcc = atan2(a.acceleration.y, sqrt(a.acceleration.x*a.acceleration.x + a.acceleration.z*a.acceleration.z)) * 180.0 / PI;
  if (!isnan(pAcc)) {
    pitchFiltrado = 0.98 * (pitchFiltrado + (g.gyro.x * 180.0 / PI) * dt) + 0.02 * pAcc;
  }
  float pitchFinal = constrain(pitchFiltrado, -90.0, 90.0);

  // =================================================================
  // 2. CÁLCULO DE YAW (Brújula Magnética 2D Desacoplada a 10Hz)
  // Se lee de forma asíncrona para no saturar el bus I2C
  // =================================================================
  if (tiempoActual - temporizadorMag >= 100) {
    temporizadorMag = tiempoActual;
    sensors_event_t m;
    
    if (mag.getEvent(&m)) {
      float Xh = m.magnetic.x;
      float Yh = m.magnetic.y;

      if (Xh != 0 || Yh != 0) {
        float yAbs = atan2(Yh, Xh) * 180.0 / PI;
        if (yAbs < 0) yAbs += 360.0;

        // Desplazamiento relativo respecto al centro calibrado
        float yRel = yAbs - yawInicial;
        if (yRel < -180.0) yRel += 360.0;
        if (yRel > 180.0)  yRel -= 360.0;

        if (!isnan(yRel)) ultimoYawValido = yRel;
      }
    }
  }

  float yawFinal = constrain(ultimoYawValido, -90.0, 90.0);

  // Empacar telemetría y enviar por radiofrecuencia
  datosEnviados.pitch = pitchFinal;
  datosEnviados.yaw = yawFinal;
  esp_now_send(macReceptora, (uint8_t *) &datosEnviados, sizeof(datosEnviados));

  // Visualización en monitor serial
  Serial.print("Pitch: "); 
  Serial.print(pitchFinal, 1);
  Serial.print("° \t| Yaw: "); 
  Serial.print(yawFinal, 1); 
  Serial.println("°");

  delay(20); // Ciclo estable a 50Hz
}