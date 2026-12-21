#include <ShiftRegister74HC595.h>
#include <Arduino.h>
#include <Wire.h>
#include <at24c04.h>
#include "wm_config.h"
#include "wm_display.h"
#include "wm_storage.h"

HardwareTimer *Timer3;
HardwareTimer *Timer1;  // Declare the timer instance

void handleStartPauseButton();
void startMotor(unsigned long duration, unsigned long step);
void stopMotor();
void startFilling();
void stopFilling(bool hasError);
void startDraining();
void handleMode1(uint32_t currentMillis);
void handleMode2(uint32_t currentMillis);
void handleErrors();
void handleButtonPress(buttonInterrupts button);
void handlePowerButton();
void cycleWashTime();
void handleDoor();
void onPulseCaptured() {
  lastPulseMillis = millis();
  if (!measureEnabled) return;  // Skip updates if measurement is disabled
  lastCapture = currentCapture;
  currentCapture = TIM3->CCR1;
  if (lastCapture != 0) {
    uint32_t period = (currentCapture >= lastCapture)
                        ? (currentCapture - lastCapture)
                        : (0xFFFF - lastCapture + currentCapture + 1);

    if (period > 2 && period < 0xFFFF) {
      uint32_t newFrequency = Timer3->getTimerClkFreq() / period;

      if (newFrequency >= MIN_VALID_FREQ && newFrequency <= MAX_VALID_FREQ) {
        invalidCount = 0;          // Reset invalid count since this is valid
        frequency = newFrequency;  // Update frequency only when valid
        if (currentError == FreqNotAvail_ERROR) currentError = NO_ERROR;  // only clear the sensor error
      } else {
        invalidCount++;  // Increment invalid counter
        if (invalidCount > INVALID_THRESHOLD) {
          frequency = 0;
          if (currentError == NO_ERROR) currentError = FreqNotAvail_ERROR;
        }
      }
    } else {
      invalidCount++;
      if (invalidCount > INVALID_THRESHOLD) {
        frequency = 0;
        if (currentError == NO_ERROR) currentError = FreqNotAvail_ERROR;
      }
    }
  }
}

void handleInterrupt() {
  for (int i = 0; i < NUM_BUTTONS - 1; i++) {                  // door (last) is polled in loop()
    if (digitalRead(buttonPins[i]) == LOW) {                   // Check which button triggered the interrupt
      buttonInterrupt = static_cast<buttonInterrupts>(i + 1);  // Map index to enum
      buttonPressed = true;                                    // Set the pressed flag
      break;
    }
  }
}
void onTimer1Interrupt() {
  saveRequested = true;  // EEPROM is written from loop(), not from the ISR
}

void setup() {
  Wire.begin();

  pinMode(inputPin, INPUT);
  pinMode(buzzerPin, OUTPUT);
  pinMode(MOTORLEFT_PIN, OUTPUT);
  pinMode(MOTORRIGHT_PIN, OUTPUT);
  pinMode(Selonide, OUTPUT);
  pinMode(DRAINPUM, OUTPUT);
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(buzzerPin, LOW);

  for (int i = 0; i < NUM_BUTTONS; i++) {
    pinMode(buttonPins[i], INPUT_PULLDOWN);
    if (i < NUM_BUTTONS - 1) {  // door sensor is polled, not interrupt driven
      attachInterrupt(digitalPinToInterrupt(buttonPins[i]), handleInterrupt, FALLING);
    }
  }
  Timer3 = new HardwareTimer(TIM3);                          // Create a HardwareTimer instance for TIM3
  Timer3->setMode(1, TIMER_INPUT_CAPTURE_RISING, inputPin);  // Configure channel 1 for input capture
  Timer3->attachInterrupt(1, onPulseCaptured);               // Attach the interrupt to channel 1
  Timer3->resume();


  uint32_t timerClock = 1000000;  // 1 MHz (default timer clock frequency on many MCUs)
  uint32_t period = 5 * timerClock;
  Timer1 = new HardwareTimer(TIM1);              // 10 seconds
  Timer1->setOverflow(period, MICROSEC_FORMAT);  // 10 Hz corresponds to a 10-second period
  Timer1->attachInterrupt(onTimer1Interrupt);
  Timer1->resume();

  off();
  previousCheck = 0;
  previousCheck = 0;
  previousRun = 0;
  previousDrainRun = 0;
  load();
  doorState = (digitalRead(doorBTN) == HIGH);  // read the real door state at boot
  if (wmState.currentMode == 1) {
    wmState.currentMode = 0;  // never auto-resume after power loss: user must press Start
  }
  lastPulseMillis = millis();
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  if (wmState.startShowing) {
    wmState.startMotorRunning = false;
  }
}


void loop() {
  unsigned long currentMillis = millis();

  handleDoor();

  if (saveRequested) {
    saveRequested = false;
    save();
  }

  if (eprom.getLastError() > 0 && currentError == NO_ERROR) {
    currentError = eeprom_ERROR;
  }

  // Sensor signal lost while a cycle is running -> E1
  if (wmState.powerOn && wmState.currentMode == 1 && currentError == NO_ERROR
      && (millis() - lastPulseMillis) > SENSOR_TIMEOUT) {
    frequency = 0;
    currentError = FreqNotAvail_ERROR;
  }

  if (buttonPressed) {
    buttonInterrupts pressed = buttonInterrupt;
    buttonPressed = false;  // always consume the press; rejected presses are discarded
    int i = static_cast<int>(pressed) - 1;
    if (i >= 0 && i < NUM_BUTTONS && currentMillis - lastDebounceTimes[i] > DEBOUNCE_DELAY) {
      lastDebounceTimes[i] = currentMillis;
      handleButtonPress(pressed);
    }
  }

  if (wmState.powerOn) {
    if (currentError == NO_ERROR) {
      if (isReset) {
        isReset = false;
      }
      digitalWrite(buzzerPin, LOW);
      if (wmState.currentMode == 1) {
        if (wmState.currentMoode == 1) {
          handleMode1(currentMillis);
        } else if (wmState.currentMoode == 2) {
          handleMode2(currentMillis);
        }
      } else {
        showNumber(wmState.selectedWashTime);
      }
    } else {
      handleErrors();
    }
  }

}  // loop



void handleMode1(uint32_t currentMillis) {
  if (wmState.startShowing) {
    CylcleWash(currentMillis);
  } else {
    int result = (wmState.washTime + 59) / 60;  // Perform integer division with ceiling logic
    showNumber(result);
  }

  if (wmState.wasRound > 0) {

    if (!wmState.startMotorRunning) {
      startMotor(startDuration, 1000);
    }

    if (isMotorRunning) {
      handleMotorOperation();
      if (wmState.startMotorRunning &&!wmState.startShowing) {
        if (currentMillis - previousCheck >= CHECK_INTERVAL) {
          checkFilling();
          previousCheck = currentMillis;
        }
      }
    } else {
      if (!wmState.startShowing) {
        if (isFilling) {
          monitorFilling();
        } else if (isFilled) {
          if (isDraining) {
            monitorDraining();
          } else if (isSpinning) {
            if (currentMillis - previousCheck >= CHECK_INTERVAL) {
              checkDraining();
              previousCheck = currentMillis;
            }
            handleRightMotorOperation();
          }
        } else if (!isMotorRunning && !isFilling && !isDraining && !isSpinning) {
          if (wmState.totalDuration > 0) {
            startFilling();
          } else if (wmState.spingDuration > 0) {
            startDraining();
            isFilled = true;
          }
        }
      }
    }
  } else {
    stopMotor();
    wmState.currentMode = 0;
  }
}


void handleMode2(uint32_t currentMillis) {
  int result = (wmState.washTime + 59) / 60;  // Perform integer division with ceiling logic
  showNumber(result);
  if (!isDraining && !isRightMotorRunning) {
    startDraining();
  } else {
    if (isDraining) {
      monitorDraining();
    } else if (isSpinning) {

      if (currentMillis - previousCheck >= CHECK_INTERVAL) {
        checkDraining();
        previousCheck = currentMillis;
      }
      handleRightMotorOperation();
    }
  }
}

// Polled every loop pass (no debounce delay): door HIGH = closed.
void handleDoor() {
  bool closed = (digitalRead(doorBTN) == HIGH);
  if (!closed) {
    doorState = false;
    bool hazardous = (wmState.currentMoode == 2 || isSpinning || isDraining);
    if (wmState.currentMode == 1 && hazardous && currentError != DoorOpen_ERROR) {
      resumeAfterDoor = true;
      currentError = DoorOpen_ERROR;
      pause();
    }
  } else if (!doorState) {
    doorState = true;
    if (currentError == DoorOpen_ERROR) {
      currentError = NO_ERROR;
      if (resumeAfterDoor) wmState.currentMode = 1;  // resume the interrupted cycle
    }
    resumeAfterDoor = false;
  }
}

void handleErrors() {
  if (currentError != DoorOpen_ERROR && !isReset) {
    stop();
    isReset = true;
  }

  displayError(currentError);
  digitalWrite(buzzerPin, HIGH);
  delay(500);
  off();
  digitalWrite(buzzerPin, LOW);
  delay(500);
}
void handleButtonPress(buttonInterrupts button) {
  switch (button) {
    case POWER_EXTI:
      handlePowerButton();
      break;

    case PROG_EXTI:
      if (wmState.currentMode == 0) {
        cycleWashTime();
      }
      break;

    case START_PAUSE_EXTI:
      handleStartPauseButton();
      break;

    case SPIN_EXTI:
      if (wmState.currentMode != 1 && doorState) {
        wmState.currentMoode = 2;
        wmState.spingDuration = onlySpinDuration;
        wmState.washTime = 180;
        wmState.selectedWashTime = 5;
        save();
      }
      break;

    default:
      break;
  }
}



void handlePowerButton() {
  if (!wmState.powerOn) {
    wmState.powerOn = true;
    wmState.selectedWashTime = 10;
    currentError = NO_ERROR;
    resumeAfterDoor = false;
  } else {
    wmState.powerOn = false;
    resumeAfterDoor = false;
    wmState.currentMode = 0;
    wmState.currentMoode = 1;
    stopMotor();
    stop();
    off();
  }
}

void cycleWashTime() {
  stopALL();
  switch (wmState.selectedWashTime) {
    case 5:
      wmState.selectedWashTime = 15;
      break;
    case 10:
      wmState.selectedWashTime = 5;
      break;
    case 15:
      wmState.selectedWashTime = 10;
      break;
  }
  stopALLS();
  save();
}

void handleStartPauseButton() {
  if (wmState.powerOn) {
    if (wmState.currentMode == 0) {
      if (!doorState) return;  // do not start with the door open
      if (wmState.currentMoode != 2) {

        if (wmState.washTime == 0) {
          wmState.washTime = wmState.selectedWashTime * 60;
          if (wmState.selectedWashTime == 5) {
            wmState.wasRound = 2;
          } else if (wmState.selectedWashTime == 10) {
            wmState.wasRound = 3;

          } else if (wmState.selectedWashTime == 15) {
            wmState.wasRound = 4;
          }
        }
      } else {
        if (wmState.spingDuration <= 0) {
          wmState.spingDuration = onlySpinDuration;
          wmState.washTime = 180;
        }
      }
      wmState.currentMode = 1;
      save();
    } else {
      wmState.currentMode = 0;
      pause();
    }
  }
}






void stopALL() {
  isSpinning = false;
  isMotorRunning = false;
  isFilling = false;
  isDraining = false;
  isRightMotorRunning = false;
  isFilled = false;
  isDrained = false;
  wmState.startShowing = false;
  wmState.totalDuration = 0;
  wmState.spingDuration = 0;
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  wmState.startMotorRunning = true;
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(Selonide, LOW);
}
void pause() {
  isSpinning = false;
  isMotorRunning = false;
  isRightMotorRunning = false;
  isFilling = false;
  isDraining = false;
  isFilled = false;
  isDrained = false;
  wmState.currentMode = 0;

  if (wmState.startShowing) {
    wmState.startMotorRunning = false;
  }
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(Selonide, LOW);
  save();
}



void stopALLS() {
  isSpinning = false;
  isMotorRunning = false;
  isFilling = false;
  isDraining = false;
  isDrained = false;
  isRightMotorRunning = false;
  isFilled = false;
  wmState.startShowing = true;
  previousCheck = millis();
  wmState.startMotorRunning = false;
  if (wmState.currentMoode == 2) {
    wmState.currentMoode = 2;
  } else {
    wmState.currentMoode = 1;
  }
  wmState.totalDuration = 0;
  wmState.spingDuration = 0;
  wmState.washTime = 0;
  wmState.wasRound = 0;
  wmState.currentMode = 0;
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(Selonide, LOW);
}

void stop() {
  wmState.startShowing = true;
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  isRuning = false;
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(Selonide, LOW);
  wmState.currentMoode = 1;
  wmState.currentMode = 0;
  wmState.totalDuration = 0;
  wmState.spingDuration = 0;
  wmState.washTime = 0;
  wmState.wasRound = 0;
  wmState.selectedWashTime = 10;
  wmState.startMotorRunning = false;

  initState();
}

void Dstop() {
  wmState.startShowing = true;
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  digitalWrite(DRAINPUM, LOW);
  digitalWrite(Selonide, LOW);
  wmState.currentMoode = 2;
  wmState.currentMode = 0;
  wmState.totalDuration = 0;
  wmState.washTime = 0;
  wmState.wasRound = 0;
  wmState.selectedWashTime = 10;
  wmState.startMotorRunning = false;
  initState();
}



void handleMotorOperation() {
  unsigned long currentMillis = millis();
  if (wmState.totalDuration < 1) {
    if (!isFilled) {
      wmState.startShowing = false;
      startFilling();
      save();

    } else {
      startDraining();
      save();
    }
    wmState.totalDuration = 0;
    return;
  }
  if (currentMillis - startTime >= 1000) {
    startTime = currentMillis;
    wmState.totalDuration--;
    if (!wmState.startShowing) {
      if (wmState.washTime > 0) {
        wmState.washTime--;
      }
    }
  }
  if (HighLowMindWorm) {
    if (currentMillis - lastStepTime >= stepTime) {
      HighLowMindWorm = false;      // Stop the motor
      previousRun = currentMillis;  // Start the off timer
      digitalWrite(MOTORLEFT_PIN, LOW);
      digitalWrite(MOTORRIGHT_PIN, LOW);
    }
  } else {
    if (currentMillis - previousRun >= 1000) {
      HighLowMindWorm = true;        // Start the motor
      lastStepTime = currentMillis;  // Start the run timer
      if (motorDirection) {
        digitalWrite(MOTORLEFT_PIN, LOW);
        digitalWrite(MOTORRIGHT_PIN, HIGH);
      } else {
        digitalWrite(MOTORLEFT_PIN, HIGH);
        digitalWrite(MOTORRIGHT_PIN, LOW);
      }

      motorDirection = !motorDirection;  // Toggle motor direction
    }
  }
}


void monitorDraining() {
  unsigned long currentMillis = millis();
  measureEnabled = false;

  if (frequency > (MAX_VALID_FREQ) || frequency < (MIN_VALID_FREQ)) {
    stopDraing(true);  // Stop filling normally (no error)
    currentError = FreqNotAvail_ERROR;
    measureEnabled = true;
    return;
  }
  measureEnabled = true;
  if (frequency >= tubEmptyFreq) {
    stopDraing(false);
    return;
  }
  if (currentMillis - startFillDrainTime >= tubShouldEmpryInTime) {
    currentError = DrainPump_ERROR;
    stopDraing(true);  // Stop draining due to error
    return;
  }
}


void checkDraining() {
  measureEnabled = false;
  if (frequency > (MAX_VALID_FREQ) || frequency <= (MIN_VALID_FREQ)) {
    stopALL();  // Stop filling normally (no error)
    currentError = FreqNotAvail_ERROR;
    measureEnabled = true;
    return;
  }
  measureEnabled = true;

  if (frequency < (tubEmptyFreq)) {
    startDraining();
    return;
  }
}




void monitorFilling() {
  unsigned long currentMillis = millis();
  measureEnabled = false;
  if (frequency > (MAX_VALID_FREQ) || frequency < (MIN_VALID_FREQ)) {
    stopFilling(true);  // Stop filling normally (no error)
    currentError = FreqNotAvail_ERROR;
    measureEnabled = true;
    return;
  }
  measureEnabled = true;

  if ((wmState.wasRound >= 3) && frequency <= tub100PercentFreq) {
    stopFilling(false);  // Stop filling normally (no error)
    return;
  } else if (wmState.wasRound == 2 && frequency < tub80PercentFreq) {
    stopFilling(false);  // Stop filling normally (no error)
    return;
  } else if (wmState.wasRound == 1 && frequency <= tub60PercentFreq) {
    stopFilling(false);  // Stop filling normally (no error)
    return;
  }
  if (currentMillis - startFillDrainTime >= tubShouldFillInTime) {
    currentError = SolenoidValve_ERROR;
    stopFilling(true);
    return;
  }
}




void checkFilling() {
  if (!isDraining && !isSpinning) {
    measureEnabled = false;
    if (frequency > (MAX_VALID_FREQ) || frequency <= (MIN_VALID_FREQ)) {
      currentError = FreqNotAvail_ERROR;
      stopMotor();
      measureEnabled = true;

      return;
    }
    measureEnabled = true;

    if ((wmState.wasRound >= 3) && frequency > tub100PercentFreq) {
      stopMotor();
      startFilling();
      // Stop filling normally (no error)
      return;
    } else if (wmState.wasRound == 2 && frequency > tub80PercentFreq) {
      stopMotor();
      startFilling();
      // Stop filling normally (no error)
      return;
    } else if (wmState.wasRound == 1 && frequency > tub60PercentFreq) {
      stopMotor();
      startFilling();
      // Stop filling normally (no error)
      return;
    }
  }
}



void stopMotor() {
  if (digitalRead(MOTORLEFT_PIN) == HIGH) {
    digitalWrite(MOTORLEFT_PIN, LOW);
  }
  if (digitalRead(MOTORRIGHT_PIN) == HIGH) {
    digitalWrite(MOTORRIGHT_PIN, LOW);
  }
  isMotorRunning = false;
  previousRun = 0;
}



void startMotor(unsigned long duration, unsigned long step) {
  wmState.totalDuration = duration;
  digitalWrite(MOTORLEFT_PIN, LOW);
  digitalWrite(MOTORRIGHT_PIN, LOW);
  motorDirection = false;
  isMotorRunning = true;
  previousRun = 0;
  currentIndex = 0;
  stepTime = step;
  startTime = millis();
  lastStepTime = 0;
  wmState.startMotorRunning = true;
}



void startFilling() {
  isFilling = true;
  startFillDrainTime = millis();
  currentIndex = 0;
  isMotorRunning = false;
  isDraining = false;
  isDrained = false;
  isSpinning = false;
  isRightMotorRunning = false;
  wmState.startShowing = false;
  isFilled = false;  // Record the start time
  digitalWrite(Selonide, HIGH);
  stopMotor();
}




void stopFilling(bool hasError) {
  digitalWrite(Selonide, LOW);
  isFilled = !hasError;  // Turn off the solenoid
  isFilling = false;
  if (isFilled) {
    previousCheck = millis();
    if (wmState.totalDuration > 0) {
      startMotor(wmState.totalDuration, 2000);
      return;
    }
    if (wmState.wasRound == 4) {
      washTime = wmState.washTime;
      int time = ((int)(washTime / 3) - SpinDuration);
      if (time < 1) time = 1;
      startMotor(time, 2000);
      return;
    }
    if (wmState.wasRound == 3) {
      washTime = wmState.washTime;
      int time = ((int)(washTime / 2) - SpinDuration);
      if (time < 1) time = 1;
      startMotor(time, 2000);
      return;
    } else if (wmState.wasRound == 2) {
      washTime = wmState.washTime;
      int time = ((int)(washTime / 2) - SpinDuration);
      if (time < 1) time = 1;
      startMotor(time, 2000);
      return;
    } else if (wmState.wasRound == 1) {
      washTime = wmState.washTime;
      int time = ((int)washTime - SpinDuration);
      if (time < 1) time = 1;
      startMotor(time, 2000);
      return;
    }
  }
}

void startDraining() {
  isDraining = true;
  isDrained = false;
  isSpinning = false;
  isRightMotorRunning = false;
  startFillDrainTime = millis();
  previousDrainRun = 0;
  stopMotor();
  digitalWrite(DRAINPUM, HIGH);
}


void stopDraing(bool hasError) {
  // digitalWrite(DRAINPUM, LOW);
  isDrained = !hasError;  // Set drainage status based on error
  isDraining = false;
  startTime = millis();
  previousCheck = millis();

  if (isDrained) {
    previousDrainRun = 0;
    if (wmState.currentMoode == 2) {
      if (wmState.spingDuration > 0) {
        startSpin(wmState.spingDuration);  // Start spinning if drained
      } else {
        startSpin(onlySpinDuration);
      }
    } else {
      if (wmState.spingDuration > 0) {
        startSpin(wmState.spingDuration);  // Start spinning if drained
      } else {
        startSpin(SpinDuration);  // Start spinning if drained
      }
    }
  }
}

void startSpin(unsigned long duration) {
  isSpinning = true;
  startTime = millis();
  wmState.spingDuration = duration;
  if (wmState.currentMoode == 2) {
    wmState.washTime = duration;
  }
  isRightMotorRunning = true;
  MotorHighLowMindWorm = false;
  // digitalWrite(MOTORRIGHT_PIN, HIGH);
}



void handleRightMotorOperation() {
  unsigned long currentMillis = millis();

  if (wmState.spingDuration <= 0) {
    stopRightMotor();
    return;
  }
  if (!MotorHighLowMindWorm) {  // Motor is OFF
    if (currentMillis - previousDrainRun >= (1000 * previousRandom)) {
      previousDrainRun = currentMillis;
      MotorHighLowMindWorm = true;         // Turn motor ON
      digitalWrite(MOTORRIGHT_PIN, HIGH);  // Set motor to HIGH (ON)
      if (previousRandom > 1) {
        previousRandom--;
      } else {
        previousRandom = 5;
      }
    }
  } else {                                            // Motor is ON
    if (currentMillis - previousDrainRun >= 10000) {  // Fixed ON duration (10 seconds)
      previousDrainRun = currentMillis;
      MotorHighLowMindWorm = false;       // Turn motor OFF
      digitalWrite(MOTORRIGHT_PIN, LOW);  // Set motor to LOW (OFF)
    }
  }


  if (currentMillis - startTime >= 1000) {
    wmState.spingDuration--;
    startTime = currentMillis;
    if (wmState.washTime > 0) {
      wmState.washTime--;
    }
  }
}

void stopRightMotor() {
  previousDrainRun = 0;
  isRightMotorRunning = false;
  startTime = millis();
  digitalWrite(DRAINPUM, LOW);
  isSpinning = false;
  wmState.spingDuration = 0;
  if (wmState.currentMoode == 1) {
    wmState.wasRound = wmState.wasRound - 1;
    stopALL();
    if (wmState.wasRound > 0) {
      startFilling();
    } else {
      stop();
    }
  } else {
    wmState.currentMoode = 1;
    stop();
  }
}
