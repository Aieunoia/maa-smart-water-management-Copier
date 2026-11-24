
#include <Arduino.h>

const int soilPin = 34;

// Valeurs observées pendant le test
const int dryValue = 3192;
const int wetValue = 292;

void setup() {
    Serial.begin(115200);
}

void loop() {
    int humidityValue = analogRead(soilPin);

    int humidityPercent = map(
        humidityValue,
        dryValue,
        wetValue,
        0,
        100
    );

    humidityPercent = constrain(humidityPercent, 0, 100);

    Serial.print("Raw value: ");
    Serial.print(humidityValue);

    Serial.print(" | Soil moisture: ");
    Serial.print(humidityPercent);
    Serial.println("%");

    delay(1000);
}
