#include <Arduino.h>
#include <WiFi.h>

void setup(){
  // Iniciamos la comunicación con el computador a 115200 baudios
  Serial.begin(115200);
  
  // Ponemos la placa en modo "estación" (requisito obligatorio para ESP-NOW)
  WiFi.mode(WIFI_MODE_STA);
  
  // Damos un par de segundos para que la placa despierte bien
  delay(2000); 
  
  // Mostramos la dirección MAC en el Monitor Serie
  Serial.println();
  Serial.print("La direccion MAC de esta placa es: ");
  Serial.println(WiFi.macAddress());
}

void loop(){
  // El loop queda vacío porque solo necesitamos leer el número una vez al encender
}