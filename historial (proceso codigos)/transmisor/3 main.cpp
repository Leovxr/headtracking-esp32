#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <MPU6050_tockn.h> // Incluimos la librería del sensor
#include <Wire.h>           // Necesaria para la comunicación I2C

// MAC de tu ESP32-CAM
uint8_t broadcastAddress[] = {0xA4, 0xCF, 0x12, 0x76, 0x0F, 0x4C};

// Definimos el objeto MPU6050
MPU6050 mpu6050(Wire); 

typedef struct struct_message {
    int anguloX; 
    int anguloY; 
} struct_message;

struct_message myData;
esp_now_peer_info_t peerInfo;

void setup() {
  Serial.begin(115200);
  Wire.begin();           // Iniciamos I2C
  mpu6050.begin();        // Iniciamos el sensor
  mpu6050.calcGyroOffsets(true); // Calibramos el sensor (deja la placa quieta al arrancar)

  WiFi.mode(WIFI_MODE_STA);
  if (esp_now_init() != ESP_OK) return;

  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  esp_now_add_peer(&peerInfo);
}

void loop() {
  mpu6050.update(); // Actualizamos datos

  // Pasamos los ángulos filtrados a la estructura
  myData.anguloX = (int)mpu6050.getAngleX(); 
  myData.anguloY = (int)mpu6050.getAngleY();

  // --- AGREGA ESTO SOLO PARA PROBAR ---
  Serial.print("X: "); Serial.print(myData.anguloX);
  Serial.print(" | Y: "); Serial.println(myData.anguloY);
  // ------------------------------------
  
  // Enviamos los datos
  esp_now_send(broadcastAddress, (uint8_t *) &myData, sizeof(myData));
  
  delay(20); // Mucho más rápido que el delay(2000) anterior para que el movimiento sea fluido
}