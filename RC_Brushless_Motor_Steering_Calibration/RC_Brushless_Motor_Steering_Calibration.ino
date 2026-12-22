//*****************************************************************************
//*********************** STEERING SERVO CALIBRATION TOOL *********************
//*****************************************************************************
// Finds the steering endpoints for the ESP-NOW RC car and prints them in the
// units the car actually uses.  Lives in the car repo, beside the car sketch,
// with an identical copy of Model_Variables.h (see README_CALIBRATION.md).
//
// The car drives the servo with ledcAttach(4, 50, 16) and ledcWrite(), so every
// value in Model_Variables.h is a 16-bit timer COUNT at 50 Hz, not microseconds:
//     counts = us x 65536 / 20000  (1 us = 3.2768 counts, 1500 us = 4915)
// This tool drives the servo exactly the same way, works in microseconds on
// screen, and prints counts to paste.
//
// It starts from the endpoints of the vehicle selected in Model_Variables.h,
// a copy of the car's file (see README).
//
// Serial Monitor: 115200 baud, line ending "Newline" - every command needs Enter.
//
// COMMANDS
//   1500   go to a position in us (moves at a safe rate, within the limits)
//   + / -  10 us        > / <  50 us
//   l      mark wheels FULL LEFT          r   mark wheels FULL RIGHT
//   m      mark wheels STRAIGHT AHEAD     c   go to the marked (or current) centre
//   s      summary + values to paste      t   slow test sweep
//   w      the car's connection wiggle (the full-speed jumps that once browned
//          out the Jeep - run it before trusting new endpoints)
//   u      unlock the wide range (600-2400 us)      h / ?   help
//
// Board: MH-ET LIVE ESP32 MiniKit, ESP32 Arduino core 3.x. No libraries.
//*****************************************************************************

#include "Model_Variables.h"

//**************** Servo output - identical to the car ************************
const int SERVO_PIN  = 4;      // GPIO 4, as the car
const int SERVO_FREQ = 50;
const int SERVO_BITS = 16;

static inline uint32_t usToCounts(int us) { return (uint32_t)((us * 65536L + 10000L) / 20000L); }
static inline int countsToUs(long c)      { return (int)((c * 20000L + 32768L) / 65536L); }

//**************** Limits and safety ******************************************
// The Jeep stalled against its end stop at full width and the stall current
// browned the ESP32 into a reboot loop.  So: a narrow range until unlocked,
// slow moves, and saved endpoints backed off from where you marked them.
int limitMin = 900;            // us, until 'u'
int limitMax = 2100;
const int WIDE_MIN = 600;
const int WIDE_MAX = 2400;
const int BACKOFF_US = 25;     // saved endpoints sit this far inside the marks
const int SLEW_US_PER_STEP = 10;   // 10 us every 20 ms = 500 us/s
const int SLEW_STEP_MS = 20;

//**************** State ******************************************************
int  currentUs;
int  markLeft = -1, markRight = -1, markMid = -1;   // us, -1 = not marked

// Starting point: the selected vehicle's endpoints, as the car would drive them
const int CFG_MIN_US = countsToUs(MV_servoMin);
const int CFG_MID_US = countsToUs(MV_servoMid);
const int CFG_MAX_US = countsToUs(MV_servoMax);

// Declared up front so the sketch does not lean on the IDE's prototype generator
void writeUs(int us);
void moveTo(int target);
void processCommand(String cmd);
bool computeResult(int &minUs, int &midUs, int &maxUs, bool &inverted);
void printSummary();
void testSweep();
void wiggle();
void printStatus();
void printHelp();

//*****************************************************************************
void writeUs(int us) {
  ledcWrite(SERVO_PIN, usToCounts(us));
}

// Ramp to a position instead of jumping, so a wrong number can't slam the
// steering into a stop at full speed.
void moveTo(int target) {
  target = constrain(target, limitMin, limitMax);
  while (currentUs != target) {
    int step = constrain(target - currentUs, -SLEW_US_PER_STEP, SLEW_US_PER_STEP);
    currentUs += step;
    writeUs(currentUs);
    delay(SLEW_STEP_MS);
  }
}

//*****************************************************************************
void setup() {
  Serial.begin(115200);
  delay(1000);

  Serial.println();
  Serial.println("=== STEERING SERVO CALIBRATION ===");
  Serial.printf("Vehicle: %s   (from Model_Variables.h)\n", VEHICLE.name);
  Serial.printf("Current: min %d (%d us)  mid %d (%d us)  max %d (%d us)  inverted %s\n",
                MV_servoMin, CFG_MIN_US, MV_servoMid, CFG_MID_US, MV_servoMax, CFG_MAX_US,
                MV_servoInverted ? "true" : "false");

  ledcAttach(SERVO_PIN, SERVO_FREQ, SERVO_BITS);
  currentUs = constrain(CFG_MID_US, limitMin, limitMax);
  writeUs(currentUs);
  Serial.printf("Servo on GPIO %d at the vehicle's centre, %d us\n\n", SERVO_PIN, currentUs);

  printHelp();
  printStatus();
}

void loop() {
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n');
    input.trim();
    if (input.length() > 0) processCommand(input);
  }
}

//*****************************************************************************
void processCommand(String cmd) {
  char c = cmd.charAt(0);

  if (isDigit(c)) {
    int us = cmd.toInt();
    if (us < limitMin || us > limitMax) {
      Serial.printf("Out of range: %d..%d us%s\n", limitMin, limitMax,
                    limitMax < WIDE_MAX ? "  ('u' widens it)" : "");
    } else {
      moveTo(us);
      printStatus();
    }
    return;
  }

  switch (c) {
    case '+': moveTo(currentUs + 10); printStatus(); break;
    case '-': moveTo(currentUs - 10); printStatus(); break;
    case '>': moveTo(currentUs + 50); printStatus(); break;
    case '<': moveTo(currentUs - 50); printStatus(); break;

    case 'l': case 'L':
      markLeft = currentUs;
      Serial.printf("FULL LEFT marked at %d us\n", markLeft);
      printSummary();
      break;
    case 'r': case 'R':
      markRight = currentUs;
      Serial.printf("FULL RIGHT marked at %d us\n", markRight);
      printSummary();
      break;
    case 'm': case 'M':
      markMid = currentUs;
      Serial.printf("STRAIGHT AHEAD marked at %d us\n", markMid);
      printSummary();
      break;

    case 'c': case 'C':
      if (markMid > 0)                        moveTo(markMid);
      else if (markLeft > 0 && markRight > 0) moveTo((markLeft + markRight) / 2);
      else                                    moveTo(CFG_MID_US);
      Serial.println("At centre");
      printStatus();
      break;

    case 's': case 'S': printSummary(); break;
    case 't': case 'T': testSweep(); break;
    case 'w': case 'W': wiggle(); break;

    case 'u': case 'U':
      limitMin = WIDE_MIN;
      limitMax = WIDE_MAX;
      Serial.printf("Range unlocked: %d..%d us. Go slowly near the ends; stop at the first strain.\n",
                    limitMin, limitMax);
      break;

    case 'h': case 'H': case '?': printHelp(); break;
    default: Serial.println("Unknown command - 'h' for help"); break;
  }
}

//*****************************************************************************
// Saved values: each end backed off toward the centre, then sorted into the
// car's min/max/inverted.  Without inversion the car maps stick-left to min;
// inverted, to max.  So inverted = the wheels-left pulse is the larger one.
bool computeResult(int &minUs, int &midUs, int &maxUs, bool &inverted) {
  if (markLeft < 0 || markRight < 0) return false;
  int dir = (markRight > markLeft) ? 1 : -1;             // toward right
  int left  = markLeft  + dir * BACKOFF_US;
  int right = markRight - dir * BACKOFF_US;
  inverted = left > right;
  minUs = min(left, right);
  maxUs = max(left, right);
  midUs = (markMid > 0) ? markMid : (minUs + maxUs) / 2;
  return true;
}

void printSummary() {
  Serial.println();
  Serial.println("--- calibration ---");
  Serial.printf("  left    %s\n", markLeft  > 0 ? String(String(markLeft) + " us").c_str()  : "not marked");
  Serial.printf("  right   %s\n", markRight > 0 ? String(String(markRight) + " us").c_str() : "not marked");
  Serial.printf("  centre  %s\n", markMid   > 0 ? String(String(markMid) + " us").c_str()
                                                : "not marked (midpoint used)");
  int mn, md, mx; bool inv;
  if (!computeResult(mn, md, mx, inv)) {
    Serial.println("  mark both left and right to get values");
    Serial.println();
    return;
  }
  int span = mx - mn;
  Serial.printf("  saved ends backed off %d us from the marks; travel %d us\n", BACKOFF_US, span);
  if (span < 300) Serial.println("  ! travel is small - check the horn and linkage");

  int midpoint = (mn + mx) / 2;
  if (markMid > 0 && abs(markMid - midpoint) > 10) {
    Serial.printf("  ! straight ahead is %+d us from the midpoint. The car steers stick-centre\n",
                  markMid - midpoint);
    Serial.println("    to the MIDPOINT, so it will pull that way. Re-centre the servo horn,");
    Serial.println("    or move one end so the midpoint lands on straight ahead.");
  }

  Serial.println();
  Serial.printf("Paste into Model_Variables.h, %s block (16-bit counts at 50 Hz):\n", VEHICLE.name);
  Serial.println("  .steering = {");
  Serial.printf("    .min = %lu,      // %d us\n", (unsigned long)usToCounts(mn), mn);
  Serial.printf("    .mid = %lu,      // %d us (straight ahead)\n", (unsigned long)usToCounts(md), md);
  Serial.printf("    .max = %lu,      // %d us\n", (unsigned long)usToCounts(mx), mx);
  Serial.printf("    .inverted = %s\n", inv ? "true" : "false");
  Serial.println("  },");
  Serial.println("  ...and the macros the running code actually reads:");
  Serial.printf("  #define MV_servoMin %lu\n", (unsigned long)usToCounts(mn));
  Serial.printf("  #define MV_servoMid %lu\n", (unsigned long)usToCounts(md));
  Serial.printf("  #define MV_servoMax %lu\n", (unsigned long)usToCounts(mx));
  Serial.printf("  #define MV_servoInverted %s\n", inv ? "true" : "false");
  if (inv != MV_servoInverted)
    Serial.println("  ! inverted differs from the current setting - this servo's left is the other way");
  Serial.println();
}

//*****************************************************************************
void testSweep() {
  int mn, md, mx; bool inv;
  if (!computeResult(mn, md, mx, inv)) { Serial.println("Mark left and right first"); return; }
  Serial.println("Slow sweep over the SAVED values (backed off from the marks)...");
  int seq[] = {md, inv ? mx : mn, md, inv ? mn : mx, md};
  const char *name[] = {"centre", "left", "centre", "right", "centre"};
  for (int i = 0; i < 5; i++) {
    Serial.printf("  %s  %d us\n", name[i], seq[i]);
    moveTo(seq[i]);
    delay(700);
  }
  Serial.println("Done");
  printStatus();
}

// The car's connection wiggle, at full speed: max, mid, min, mid, 500 ms each
// (Connection_Handler.ino).  This is the move that stalled the Jeep.
void wiggle() {
  int mn, md, mx; bool inv;
  if (!computeResult(mn, md, mx, inv)) { Serial.println("Mark left and right first"); return; }
  Serial.println("Connection wiggle at full speed, as the car does it. Watch for strain or a reset.");
  int seq[] = {mx, md, mn, md};
  for (int i = 0; i < 4; i++) { writeUs(seq[i]); delay(500); }
  currentUs = md;
  Serial.println("Done - if the board did not reset, these endpoints are safe on this power supply");
  printStatus();
}

//*****************************************************************************
void printStatus() {
  const int W = 25;
  int pos  = map(currentUs, limitMin, limitMax, 0, W - 1);
  int ctr  = W / 2;
  Serial.print("  ");
  Serial.print(limitMin);
  Serial.print(" [");
  for (int i = 0; i < W; i++) Serial.print(i == pos ? '#' : (i == ctr ? '|' : '.'));
  Serial.print("] ");
  Serial.print(limitMax);
  Serial.printf("   now %d us = %lu counts\n> ", currentUs, (unsigned long)usToCounts(currentUs));
}

void printHelp() {
  Serial.println("Commands (each followed by Enter):");
  Serial.println("  1500    go to 1500 us        + / -   10 us      > / <   50 us");
  Serial.println("  l  mark FULL LEFT     r  mark FULL RIGHT     m  mark STRAIGHT AHEAD");
  Serial.println("  c  go to centre       s  summary + values    t  slow test sweep");
  Serial.println("  w  car's connection wiggle (full speed)      u  unlock 600-2400 us");
  Serial.println("Procedure: move until the wheels just reach full left -> l; full right -> r;");
  Serial.println("straight ahead -> m; then s, t and w. Stop at the first sound of strain.");
  Serial.printf("Range now %d..%d us. Saved ends are backed off %d us from the marks.\n\n",
                limitMin, limitMax, BACKOFF_US);
}
