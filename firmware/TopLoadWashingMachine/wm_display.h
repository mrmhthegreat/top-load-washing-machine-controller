ShiftRegister74HC595 sr(2, MOSI, SCK, PA4);
void showC(uint8_t first, uint8_t second) {
  uint8_t numberToPrint[] = { second, first };
  sr.setAll(numberToPrint);
}
void CylcleWash(unsigned long currentMillis) {
  if (currentMillis - previousMillis >= 300) {
    previousMillis = currentMillis;  // Update the previousMillis time
    if (currentIndex == 0) {
      showC(digits[11], cyclye[currentIndex]);
    } else if (currentIndex >= 1 && currentIndex < 5) {
      showC(cyclye[currentIndex], digits[11]);
    } else if (currentIndex > 4) {
      showC(digits[11], cyclye[currentIndex]);
    }
    currentIndex++;
    if (currentIndex >= 8) {
      currentIndex = 0;  // Reset to the beginning of the cycle
    }
  }
}



void showNError(int num) {
  digit2 = num;
  uint8_t numberToPrint[] = { digits[10], digits[digit2] };
  sr.setAll(numberToPrint);
}
void off() {
  uint8_t numberToPrint[] = { digits[11], digits[11] };
  sr.setAll(numberToPrint);
}

void showNumber(int num) {
  digit2 = num % 10;
  digit1 = (num / 10) % 10;
  if (isSpinning || isMotorRunning) {
    unsigned long currentMillis = millis();
    if (currentMillis - lastBlink >= blinkInterval) {
      lastBlink = currentMillis;
      dotState = !dotState;  // Toggle dotState
    }
  }
  if (isSpinning) {
    uint8_t digit1WithDot = digits[digit2];  // Start with the original digit
    if (dotState) {
      digit1WithDot &= ~B10000000;  // Turn ON dot (clear bit 7)
    } else {
      digit1WithDot |= B10000000;  // Turn OFF dot (set bit 7)
    }


    uint8_t numberToPrint[] = { digits[digit1], digit1WithDot };
    sr.setAll(numberToPrint);
  } else if (isMotorRunning) {

    uint8_t digit1WithDot = digits[digit1];  // Start with the original digit
    if (dotState) {
      digit1WithDot &= ~B10000000;  // Turn ON dot (clear bit 7)
    } else {
      digit1WithDot |= B10000000;  // Turn OFF dot (set bit 7)
    }


    uint8_t numberToPrint[] = { digit1WithDot, digits[digit2] };
    sr.setAll(numberToPrint);
  } else {
    uint8_t numberToPrint[] = { digits[digit1], digits[digit2] };
    sr.setAll(numberToPrint);
  }
}

void displayError(ErrorCode error) {
  switch (error) {
    case eeprom_ERROR:
      showNError(0);
      break;
    case FreqNotAvail_ERROR:
      showNError(1);
      // showNumber(frequency / 1000);
      break;
    case SolenoidValve_ERROR:
      showNError(2);
      break;
    case DrainPump_ERROR:
      showNError(3);

      break;
    case DoorOpen_ERROR:
      showNError(4);
      break;


    default:
      break;
  }
}
