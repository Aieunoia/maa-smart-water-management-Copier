const int soilPin = 34;

void setup() {
  Serial.begin(115200);
}

void loop() {
  int humidityValue = analogRead(soilPin);

  Serial.print("Soil moisture: ");
  Serial.println(humidityValue);

  delay(1000);
}
