#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>

// REEMPLAZA ESTO CON LA MAC DE TU ESP32-CAM:
uint8_t broadcastAddress[] = {0xA4, 0xCF, 0x12, 0x76, 0x0F, 0x4C};

typedef struct struct_message {
    int id;
    int valor;
} struct_message;

struct_message myData;
esp_now_peer_info_t peerInfo;

void setup() {
  Serial.begin(115200);
  WiFi.mode(WIFI_MODE_STA);

  if (esp_now_init() != ESP_OK) {
    Serial.println("Error inicializando ESP-NOW");
    return;
  }

  memcpy(peerInfo.peer_addr, broadcastAddress, 6);
  peerInfo.channel = 0;  
  peerInfo.encrypt = false;
  
  if (esp_now_add_peer(&peerInfo) != ESP_OK){
    Serial.println("Fallo al agregar par");
    return;
  }
}

void loop() {
  myData.id = 1;
  myData.valor++;
  
  esp_err_t result = esp_now_send(broadcastAddress, (uint8_t *) &myData, sizeof(myData));
  
  if (result == ESP_OK) {
    Serial.println("Enviado con éxito");
  } else {
    Serial.println("Error al enviar");
  }
  delay(2000); // Envía cada 2 segundos
}