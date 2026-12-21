#define LOAD PA4
#define inputPin PA6
#define buzzerPin PB1
#define powerBtn PB6
#define startPauseBtns PB5
#define programBTN PB4
#define doorBTN PB7
#define spinBTN PB3
#define MOTORLEFT_PIN PA0
#define MOTORRIGHT_PIN PA1
#define DRAINPUM PA2
#define Selonide PA3
#define NUM_BUTTONS 5  // Number of buttons
#define DEBOUNCE_DELAY 300
#define SENSOR_TIMEOUT 3000  // ms without sensor pulses while running -> E1
#define EEPROM_ADDRESS 0x50
#define onlySpinDuration 300
#define SpinDuration 60
#define MIN_VALID_FREQ 15000
#define MAX_VALID_FREQ 30000
#define INVALID_THRESHOLD 4

const int buttonPins[NUM_BUTTONS] = { powerBtn, programBTN, startPauseBtns, spinBTN, doorBTN };  // Pins connected to the buttons
unsigned long lastDebounceTimes[NUM_BUTTONS] = { 0 };                                            // Last debounce time for each button
                                                                                                 // Consecutive invalid frequency readings allowed

volatile uint32_t frequency = 0;  // Calculated frequency
volatile uint8_t invalidCount = 0;
volatile uint32_t lastCapture = 0;
volatile uint32_t currentCapture = 0;
volatile uint32_t previousMillis = 0;
volatile uint32_t previousCheck = 0;
volatile uint32_t previousRun = 0;
volatile uint8_t previousRandom = 5;
const uint32_t CHECK_INTERVAL = 10000;  // 30 seconds
volatile uint32_t previousDrainRun = 0;
volatile uint8_t currentIndex = 0;

bool dotState = false;    // Keeps track of dot blinking state
volatile uint32_t lastBlink = 0; // Stores the last time the dot toggled
const  uint32_t  blinkInterval = 1000; // 1 second (1000 ms)

enum ErrorCode {
  NO_ERROR,
  DrainPump_ERROR,
  SolenoidValve_ERROR,
  DoorOpen_ERROR,
  FreqNotAvail_ERROR,
  eeprom_ERROR,
};


int digit1, digit2;
uint8_t digits[] = {
  B11000000,  // 0
  B11111001,  // 1
  B10100100,  // 2
  B10110000,  // 3
  B10011001,  // 4
  B10010010,  // 5
  B10000010,  // 6
  B11111000,  // 7
  B10000000,  // 8
  B10010000,  // 9
  B10000110,  // E
  B11111111,  //
};
uint8_t cyclye[] = {
  B11111110,
  B11111110,
  B11111101,
  B11111011,
  B11110111,
  B11110111,
  B11101111,
  B11011111,
};


bool found = false;

bool doorState = true;           // true = door closed
bool resumeAfterDoor = false;    // cycle was running when the door opened
volatile bool saveRequested = false;  // set by timer ISR, handled in loop()
volatile uint32_t lastPulseMillis = 0;
#define tubEmptyFreq 25000
#define tub30PercentFreq 24500
#define tub60PercentFreq 24000
#define tub80PercentFreq 23500
#define tub100PercentFreq 22000
ErrorCode currentError = NO_ERROR;
volatile uint32_t washTime = 0;
enum buttonInterrupts {
  NONE_EXTI,
  POWER_EXTI,
  PROG_EXTI,
  START_PAUSE_EXTI,
  SPIN_EXTI,
  DOOR_EXTI,
};
volatile buttonInterrupts buttonInterrupt = NONE_EXTI;  // Tracks which button triggered the interrupt
bool buttonPressed = false;                             // Flag to indicate a button press

volatile uint32_t startTime = 0;
volatile uint32_t lastStepTime = 0;
volatile uint32_t stepTime = 0;
const uint32_t startDuration = 10;
const uint32_t tubShouldFillInTime = 480000;
const uint32_t tubShouldEmpryInTime = 480000;
volatile uint32_t startFillDrainTime = 0;

volatile bool measureEnabled = true;  // Flag to enable/disable measurement

bool isSpinning = false;
bool isFilling = false;
bool isMotorRunning = false;
bool isReset = false;
bool isDraining = false;
bool isDrained = false;
bool isRightMotorRunning = false;
bool MotorHighLowMindWorm = false;
bool HighLowMindWorm = false;
bool isFilled = false;
bool motorDirection = false;
bool isRuning = false;
// long totalDurationMillis;  // For internal calculations (not saved in EEPROM)
// long washTimeMillis;

typedef struct {
  bool startMotorRunning;
  uint16_t totalDuration;
  uint16_t spingDuration;
  uint8_t wasRound;
  uint16_t washTime;
  bool startShowing;
  uint8_t selectedWashTime;
  uint8_t currentMode;
  uint8_t currentMoode;
  bool powerOn;
  bool init;

} washingMachineState;


washingMachineState wmState;
