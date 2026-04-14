#include <SPI.h>

// Define Chip Select (CS) pins
#define CS1 10  // Thermocouple 1
#define CS2 9   // Thermocouple 2

// Define the SPI settings for the MAX31855:
// Max frequency is 5MHz, uses MSB first, and operates in SPI Mode 0.
const SPISettings max31855_settings(4000000, MSBFIRST, SPI_MODE0);

/**
 * @brief Reads temperature from a MAX31855 and calculates the equivalent thermocouple voltage.
 * * @param csPin The Chip Select pin for the specific MAX31855.
 * @param voltage_out Reference to store the calculated thermocouple voltage in µV.
 * @return double The temperature of the thermocouple tip in °C, or NAN on fault.
 */
double readThermocoupleTemp(int csPin, double &voltage_out) {
  uint32_t data = 0;

  // Start the SPI transaction
  SPI.beginTransaction(max31855_settings);
  
  digitalWrite(csPin, LOW);
  // Small delay for chip selection settling (often not strictly necessary but safe)
  delayMicroseconds(1); 

  // Read 4 bytes (32 bits) of data
  for (int i = 0; i < 4; i++) {
    data <<= 8;
    data |= SPI.transfer(0x00);
  }

  digitalWrite(csPin, HIGH);

  // End the SPI transaction
  SPI.endTransaction();
  
  // Check for Fault (Bit D16)
  if (data & 0x00010000) {
    Serial.print("Error on CS");
    Serial.print(csPin == CS1 ? "1" : "2");
    Serial.println(": Fault detected in thermocouple reading (Open/Short/GND)!");
    voltage_out = NAN;
    return NAN;
  }

  // --- Thermocouple Temperature Calculation ---
  // Bits D30-D18 (14-bit signed, LSB = 0.25°C)
  int16_t rawTemp = (data >> 18) & 0x3FFF;
  // Sign extension for negative temperatures
  if (data & 0x80000000) rawTemp |= 0xC000; 

  double thermocoupleTemp = rawTemp * 0.25;

  // --- Cold Junction Temperature Calculation ---
  // Bits D15-D4 (12-bit signed, LSB = 0.0625°C)
  int16_t coldJunctionRaw = (data >> 4) & 0x0FFF;
  // Sign extension
  if (data & 0x00008000) coldJunctionRaw |= 0xF000; 
  double coldJunctionTemp = coldJunctionRaw * 0.0625;

  // Calculation of Thermocouple Voltage (µV)
  // This uses the average Seebeck coefficient for a Type K thermocouple (approx 41.276 µV/°C).
  // V_out = S_avg * (T_TC - T_CJ)
  voltage_out = (thermocoupleTemp - coldJunctionTemp) * 41.276;

  return thermocoupleTemp;
}

void setup() {
  Serial.begin(9600);
  
  // Initialize CS pins
  pinMode(CS1, OUTPUT);
  pinMode(CS2, OUTPUT);
  digitalWrite(CS1, HIGH);
  digitalWrite(CS2, HIGH);
  
  // Start SPI interface
  SPI.begin();

  // CSV Header
  Serial.println("CH1:T1(°C),CH2:T2(°C),CH3:ΔT(°C),CH4:V1(mV),CH5:V2(mV),CH6:ΔV(mV),CH7:S(µV/°C)");
}

void loop() {
  double voltageTC1, voltageTC2;

  double tempTC1 = readThermocoupleTemp(CS1, voltageTC1);
  double tempTC2 = readThermocoupleTemp(CS2, voltageTC2);

  // Robust Error Handling: Check if either reading is a fault (NAN)
  if (isnan(tempTC1) || isnan(tempTC2)) {
    // Output NAN for all data points if an error occurred
    Serial.println("NAN,NAN,NAN,NAN,NAN,NAN,NAN");
    delay(1000); 
    return; // Skip calculations for this cycle
  }

  // Both temperatures are valid, proceed with calculations
  double tempDiff = tempTC1 - tempTC2;
  double voltDiff = voltageTC1 - voltageTC2;  // µV

  // Calculate Seebeck Coefficient (S = ΔV / ΔT)
  // Use a small constant (1e-6) to prevent division by zero if ΔT is zero.
  double seebeckCoeff = voltDiff / (tempDiff != 0 ? tempDiff : 1e-6);

  // Output as single CSV row: CH1 to CH7
  // Temperatures in °C (2 decimal places)
  Serial.print(tempTC1, 2);              Serial.print(",");
  Serial.print(tempTC2, 2);              Serial.print(",");
  Serial.print(tempDiff, 2);             Serial.print(",");
  
  // Voltages in mV (4 decimal places: µV / 1000.0)
  Serial.print(voltageTC1 / 1000.0, 4);  Serial.print(",");
  Serial.print(voltageTC2 / 1000.0, 4);  Serial.print(",");
  Serial.print(voltDiff / 1000.0, 4);    Serial.print(",");
  
  // Seebeck Coefficient in µV/°C (4 decimal places)
  Serial.println(seebeckCoeff, 4);

  delay(1000);  // 1-second interval
}