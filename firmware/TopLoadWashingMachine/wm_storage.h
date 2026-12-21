
AT24C04 eprom(EEPROM_ADDRESS);

// Writes only when the state changed, to limit EEPROM wear.
// Must only be called from the main loop (never from an interrupt).
void save() {
  static washingMachineState lastSaved;
  static bool haveSaved = false;
  if (haveSaved && memcmp(&lastSaved, &wmState, sizeof(wmState)) == 0) return;
  eprom.put(0, wmState);
  if (eprom.getLastError() == 0) {
    memcpy(&lastSaved, &wmState, sizeof(wmState));
    haveSaved = true;
  }
}

void loadwmState() {
  // Fields are unsigned, so only upper bounds are meaningful.
  if (wmState.totalDuration > 900) wmState.totalDuration = 0;
  if (wmState.spingDuration > onlySpinDuration) wmState.spingDuration = 0;
  if (wmState.wasRound > 4) wmState.wasRound = 0;  // 15 min program uses 4 rounds
  if (wmState.washTime > 900) wmState.washTime = 0;
  if (wmState.selectedWashTime != 5 && wmState.selectedWashTime != 10 && wmState.selectedWashTime != 15) wmState.selectedWashTime = 10;
  if (wmState.currentMode > 1) wmState.currentMode = 0;
  if (wmState.currentMoode < 1 || wmState.currentMoode > 2) wmState.currentMoode = 1;
}
void initState() {
  isMotorRunning = false;
  isDraining = false;
  isDrained = false;
  isSpinning = false;
  isRightMotorRunning = false;
  isFilling = false;
  isFilled = false;
  wmState.startShowing = true;
  wmState.startMotorRunning = false;
  wmState.totalDuration = 0;
  if (wmState.currentMoode != 2) {
    wmState.spingDuration = 0;
  }
  wmState.wasRound = 0;
  wmState.washTime = 0;
  wmState.selectedWashTime = 10;
  wmState.currentMode = 0;
  wmState.init = false;
  save();
}
void load() {
  eprom.get(0, wmState);
  loadwmState();
  if (wmState.init) {
    initState();
  }
}
