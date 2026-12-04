#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <Wire.h>
#include <Adafruit_Sensor.h>
#include <Adafruit_MPU6050.h>

// --- TU MAC YA PUESTA ---
uint8_t macReceptora[] = {0xA4, 0xCF, 0x12, 0x76, 0x0F, 0x4C};

Adafruit_MPU6050 mpu;

typedef struct struct_message {
  float pitch; 
  float yaw;   
} struct_message;

struct_message datosEnviados;
esp_now_peer_info_t peerInfo;

float pitchAnterior = 0.0;
float yawAnterior = 0.0;

void OnDataSent(const uint8_t *mac_addr, esp_now_send_status_t status) {}

void setup() {
  Serial.begin(115200);
  Wire.begin();
  
  Serial.println("\n--- INICIANDO TRANSMISOR BLINDADO ---");

  if (!mpu.begin()) {
    Serial.println("Error: No se encontró el MPU6050");
    while (1);
  }

  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) return;
  esp_now_register_send_cb(OnDataSent);
  
  memcpy(peerInfo.peer_addr, macReceptora, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);

  Serial.println("Calibrando MPU6050 (No lo muevas)...");
  
  // Promediar 50 lecturas iniciales para evitar un 'nan' al arranque
  float sumaPitch = 0;
  for(int i = 0; i < 50; i++) {
    sensors_event_t a, g, temp;
    mpu.getEvent(&a, &g, &temp);
    float p = atan2(-a.acceleration.x, sqrt(a.acceleration.y * a.acceleration.y + a.acceleration.z * a.acceleration.z)) * 180 / PI;
    if(!isnan(p)) sumaPitch += p;
    delay(20);
  }
  pitchAnterior = sumaPitch / 50.0;
  
  Serial.println("¡Sistema calibrado y transmitiendo!");
}

void loop() {
  sensors_event_t a, g, temp;
  mpu.getEvent(&a, &g, &temp);

  // 1. Cálculo matemático protegido
  float valY = a.acceleration.y * a.acceleration.y;
  float valZ = a.acceleration.z * a.acceleration.z;
  float raiz = sqrt(valY + valZ);

  float pitchGrados = pitchAnterior; // Por defecto usamos el último bueno

  // Solo calculamos si la raíz es un número real coherente
  if (raiz != 0 && !isnan(raiz)) {
    float pitchRad = atan2(-a.acceleration.x, raiz);
    float calculo = pitchRad * 180.0 / PI;
    
    // Verificamos que el resultado final no sea 'nan' ni infinito
    if (!isnan(calculo) && !isinf(calculo)) {
      pitchGrados = constrain(calculo, -90.0, 90.0);
      pitchAnterior = pitchGrados; // Guardamos como válido
    }
  }

  // Mandamos 0.0 fijo al Yaw mientras mantenemos desconectada la brújula
  datosEnviados.pitch = pitchGrados;
  datosEnviados.yaw = 0.0; 

  esp_now_send(macReceptora, (uint8_t *) &datosEnviados, sizeof(datosEnviados));

  Serial.print("Pitch Enviado: ");
  Serial.print(datosEnviados.pitch);
  Serial.print("° | Yaw Enviado: ");
  Serial.println(datosEnviados.yaw);

  delay(50); 
}