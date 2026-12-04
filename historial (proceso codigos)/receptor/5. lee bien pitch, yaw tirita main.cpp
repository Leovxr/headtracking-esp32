#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <ESP32Servo.h>

// Pines para los servos en la ESP32-CAM (Usar pines libres de SD)
const int pinServoArribaAbajo = 14; 
const int pinServoIzqDer = 15;

Servo servoTilt; // Arriba y abajo (Pitch)
Servo servoPan;  // Izquierda y derecha (Yaw)

// Estructura de datos (Debe ser idéntica al transmisor)
typedef struct struct_message {
  float pitch; 
  float yaw;   
} struct_message;

struct_message datosRecibidos;

// Función que se ejecuta cuando llega un dato
void OnDataRecv(const uint8_t * mac, const uint8_t *incomingData, int len) {
  memcpy(&datosRecibidos, incomingData, sizeof(datosRecibidos));
  
  // Imprimir para comprobar que recibe
  Serial.print("Datos recibidos -> Pitch: ");
  Serial.print(datosRecibidos.pitch);
  Serial.print(" | Yaw: ");
  Serial.println(datosRecibidos.yaw);

  // Mapear el Pitch (-90 a 90 grados físicos) a rango del servo (0 a 180)
  // Ajusta estos valores si tu servo gira al revés
  int anguloTilt = map(datosRecibidos.pitch, -90, 90, 0, 180);
  
  // Mapear el Yaw (-90 a 90 grados relativos) a rango del servo (0 a 180)
  // Nota: limitamos la lectura de -90 a 90 para no forzar el servo más allá de sus 180 grados
  float yawLimitado = constrain(datosRecibidos.yaw, -90, 90);
  int anguloPan = map(yawLimitado, -90, 90, 0, 180);

  // Mover servos
  servoTilt.write(anguloTilt);
  servoPan.write(anguloPan);
}

void setup() {
  Serial.begin(115200);
  Serial.println("\n--- INICIANDO SISTEMA RECEPTOR (CAM) ---");

  // Configurar servos
  servoTilt.setPeriodHertz(50);
  servoPan.setPeriodHertz(50);
  servoTilt.attach(pinServoArribaAbajo, 500, 2400);
  servoPan.attach(pinServoIzqDer, 500, 2400);

  // CENTRAR SERVOS AL INICIAR
  Serial.println("Centrando servomotores a 90 grados...");
  servoTilt.write(90);
  servoPan.write(90);
  delay(1000); // Darle tiempo a los servos para llegar al centro

  // Configurar ESP-NOW
  WiFi.mode(WIFI_STA);
  if (esp_now_init() != ESP_OK) {
    Serial.println("Error inicializando ESP-NOW");
    return;
  }
  Serial.println("ESP-NOW iniciado correctamente. Esperando datos...");

  // Registrar la función de recepción
  esp_now_register_recv_cb(OnDataRecv);
}

void loop() {
  // El loop queda vacío, la magia ocurre sola en la función OnDataRecv
}