/* 
   - HC-05 wiring: VCC->5V, GND->GND, TXD->RX1(pin19), RXD<-TX1(pin18)
   - LEDs:
       GREEN -> pin 22 (through 220Ω to LED anode; cathode -> GND)
       RED   -> pin 23 (through 220Ω to LED anode; cathode -> GND)
   - Open Serial Monitor at 115200 for debug output if needed
*/

#include <LiquidCrystal.h>

// LCD pins (4-bit)
const uint8_t RS = 8, EN = 9, D4p = 4, D5p = 5, D6p = 6, D7p = 7;
LiquidCrystal lcd(RS, EN, D4p, D5p, D6p, D7p);

// Buttons
const uint8_t btnUpPin    = 2;
const uint8_t btnDownPin  = 3;
const uint8_t btnLeftPin  = 10;
const uint8_t btnRightPin = 11;

// Buzzer (active)
const uint8_t buzzerPin = 12;
unsigned long buzzerEndAt = 0;
const unsigned long BUZZ_SHORT_MS = 40;
const unsigned long BUZZ_GAMEOVER_MS = 650;

// LEDs
const uint8_t GREEN_LED_PIN = 22;
const uint8_t RED_LED_PIN   = 23;

// Display geometry
const uint8_t COLS = 20, ROWS = 4;

// Mode
enum AppMode { MODE_MENU, MODE_SNAKE, MODE_PONG };
AppMode mode = MODE_MENU;

// -------------------- Debounce --------------------
struct BtnState {
  uint8_t pin;
  int lastReading;
  int stableState;
  unsigned long lastChange;
  bool pressedEvent;
};
BtnState btns[4];
const unsigned long debounceDelay = 40;

void initBtn(int i, int pin) {
  btns[i].pin = pin;
  btns[i].lastReading = HIGH;
  btns[i].stableState = HIGH;
  btns[i].lastChange = 0;
  btns[i].pressedEvent = false;
}

void updateDebounce() {
  for (int i = 0; i < 4; ++i) {
    int reading = digitalRead(btns[i].pin);
    if (reading != btns[i].lastReading) {
      btns[i].lastChange = millis();
      btns[i].lastReading = reading;
    } else {
      if ((millis() - btns[i].lastChange) > debounceDelay) {
        if (btns[i].stableState != reading) {
          btns[i].stableState = reading;
          if (reading == LOW) btns[i].pressedEvent = true;
        }
      }
    }
  }
}

bool consumePress(int i) {
  if (btns[i].pressedEvent) { btns[i].pressedEvent = false; return true; }
  return false;
}

// -------------------- Buzzer (non-blocking) --------------------
void startBuzzerMs(unsigned long ms) {
  digitalWrite(buzzerPin, HIGH);
  buzzerEndAt = millis() + ms;
}
void playShortBeep(){ startBuzzerMs(BUZZ_SHORT_MS); }
void playGameOverTone(){ startBuzzerMs(BUZZ_GAMEOVER_MS); }
void checkBuzzer(){
  if (buzzerEndAt != 0 && millis() >= buzzerEndAt) { digitalWrite(buzzerPin, LOW); buzzerEndAt = 0; }
}

// -------------------- Helpers --------------------
uint8_t rowOf(int idx){ return idx / COLS; }
uint8_t colOf(int idx){ return idx % COLS; }
int toIdx(int r, int c){
  if (r < 0) r += ROWS;
  if (c < 0) c += COLS;
  return (r % ROWS) * COLS + (c % COLS);
}

// -------------------- SNAKE --------------------
const unsigned long SNAKE_MOVE_DEFAULT = 300;
unsigned long snakeMoveInterval = SNAKE_MOVE_DEFAULT;
unsigned long snakeLastMove = 0;
const uint8_t SNAKE_CELLS = COLS * ROWS;
int snakeArr[SNAKE_CELLS];
int snakeLen = 0;
int snakeDir = 1; // 0=up,1=right,2=down,3=left
int snakeFood = -1;
bool snakeGameOver = false;

bool snakePosOccupied(int idx){
  for (int i=0;i<snakeLen;i++) if (snakeArr[i]==idx) return true;
  return false;
}
void snakePlaceFood(){
  if (snakeLen >= SNAKE_CELLS){ snakeFood = -1; return; }
  int tries = 0;
  while (tries < 2000){
    int r = random(0, ROWS);
    int c = random(0, COLS);
    int idx = toIdx(r,c);
    if (!snakePosOccupied(idx)){ snakeFood = idx; return; }
    ++tries;
  }
  for (int i=0;i<SNAKE_CELLS;i++) if (!snakePosOccupied(i)){ snakeFood = i; return; }
  snakeFood = -1;
}
void snakeDrawCell(int idx, char ch){
  lcd.setCursor(colOf(idx), rowOf(idx));
  lcd.write(ch);
}
void snakeDrawAll(){
  for (int r=0;r<ROWS;r++){
    for (int c=0;c<COLS;c++){
      int idx = toIdx(r,c);
      char ch = ' ';
      if (idx == snakeArr[0]) ch = 'O';
      else {
        bool found=false;
        for (int i=1;i<snakeLen;i++) if (snakeArr[i]==idx){ ch='o'; found=true; break; }
        if (!found && idx==snakeFood) ch='*';
      }
      snakeDrawCell(idx,ch);
    }
  }
}
void snakeGameOverScreen(){
  snakeGameOver = true;
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Snake - Game Over");
  lcd.setCursor(0,1); lcd.print("Score:");
  lcd.print(snakeLen - 3);
  lcd.setCursor(0,2); lcd.print("Press LEFT to menu");
  lcd.setCursor(0,3); lcd.print("or any btn to retry");
  playGameOverTone();
}
void snakeSetup(){
  randomSeed(analogRead(0));
  snakeLen = 3;
  int startR = 1, startC = 8;
  for (int i=0;i<snakeLen;i++) snakeArr[i] = toIdx(startR, startC - i);
  snakeDir = 1;
  snakePlaceFood();
  snakeLastMove = millis();
  snakeMoveInterval = SNAKE_MOVE_DEFAULT;
  snakeGameOver = false;
  lcd.clear();
  snakeDrawAll();
}
void snakeMove(){
  if (snakeGameOver) return;
  int head = snakeArr[0];
  int hr = rowOf(head), hc = colOf(head);
  int nr = hr, nc = hc;
  if (snakeDir==0) nr = hr - 1;
  else if (snakeDir==1) nc = hc + 1;
  else if (snakeDir==2) nr = hr + 1;
  else if (snakeDir==3) nc = hc - 1;

  // wrap edges
  if (nr < 0) nr = ROWS - 1;
  if (nr >= ROWS) nr = 0;
  if (nc < 0) nc = COLS - 1;
  if (nc >= COLS) nc = 0;

  int newHead = toIdx(nr,nc);
  bool willGrow = (newHead == snakeFood);

  // collision detection (allow moving into tail if not growing)
  bool occupied=false;
  for (int i=0;i<snakeLen;i++) if (snakeArr[i]==newHead){ occupied=true; break; }
  if (occupied && !(newHead==snakeArr[snakeLen-1] && !willGrow)){
    snakeGameOverScreen();
    return;
  }

  // shift
  for (int i=snakeLen;i>0;i--) snakeArr[i] = snakeArr[i-1];
  snakeArr[0] = newHead;
  if (willGrow){
    snakeLen++;
    if (snakeLen> SNAKE_CELLS) snakeLen = SNAKE_CELLS;
    snakePlaceFood();
    if (snakeMoveInterval > 100) snakeMoveInterval -= 10;
  }
  snakeDrawAll();
}

// -------------------- PONG --------------------
const unsigned long PONG_MOVE_START = 220;
unsigned long pongMoveInterval = PONG_MOVE_START;
unsigned long pongLastMove = 0;
const uint8_t PADDLE_HEIGHT = 2;
int leftPaddleRow = 1, rightPaddleRow = 1;
int ballX=0, ballY=0;
int ballDirX = 1, ballDirY = 0;
int scoreL = 0, scoreR = 0;
bool pongGameOver = false;
const int PONG_GAMEOVER_SCORE = 10;

int clampPaddleRow(int r){
  if (r < 0) return 0;
  if (r > ROWS - PADDLE_HEIGHT) return ROWS - PADDLE_HEIGHT;
  return r;
}
void pongClearPlayfield(){
  for (uint8_t r=0;r<ROWS;r++){
    lcd.setCursor(0,r);
    for (uint8_t c=0;c<COLS;c++) lcd.write(' ');
  }
}
void pongDrawPaddles(){
  for (uint8_t r=0;r<ROWS;r++){
    lcd.setCursor(0,r);
    bool filled = (r >= leftPaddleRow && r < leftPaddleRow + PADDLE_HEIGHT);
    lcd.write(filled ? '|' : ' ');
  }
  for (uint8_t r=0;r<ROWS;r++){
    lcd.setCursor(COLS-1,r);
    bool filled = (r >= rightPaddleRow && r < rightPaddleRow + PADDLE_HEIGHT);
    lcd.write(filled ? '|' : ' ');
  }
}
void pongDrawBall(){ lcd.setCursor(ballX, ballY); lcd.write('O'); }
void pongDrawScores(){ lcd.setCursor(1,0); lcd.print(scoreL); lcd.setCursor(COLS-2,0); lcd.print(scoreR); }
void pongDrawAll(){ pongClearPlayfield(); pongDrawPaddles(); pongDrawBall(); pongDrawScores(); }
void pongServe(bool toRight){
  ballX = COLS/2; ballY = ROWS/2;
  ballDirX = toRight ? 1 : -1;
  ballDirY = random(-1,2);
  pongMoveInterval = PONG_MOVE_START;
  pongLastMove = millis();
}
void pongReset(){
  leftPaddleRow = clampPaddleRow((ROWS - PADDLE_HEIGHT)/2);
  rightPaddleRow = clampPaddleRow((ROWS - PADDLE_HEIGHT)/2);
  scoreL = 0; scoreR = 0; pongGameOver = false;
  pongServe(random(0,2)==1);
  pongDrawAll();
}
void pongGameOverScreen(){
  pongGameOver = true;
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Pong - Game Over");
  lcd.setCursor(0,1); lcd.print("Score ");
  lcd.print(scoreL); lcd.print(" : "); lcd.print(scoreR);
  lcd.setCursor(0,2); lcd.print("Press RIGHT to menu");
  lcd.setCursor(0,3); lcd.print("or any btn to retry");
  playGameOverTone();
}
void pongStep(){
  if (pongGameOver) return;
  int nx = ballX + ballDirX;
  int ny = ballY + ballDirY;
  if (ny < 0){ ny = 0; ballDirY = -ballDirY; }
  if (ny >= ROWS){ ny = ROWS-1; ballDirY = -ballDirY; }
  if (nx <= 0){
    if (ny >= leftPaddleRow && ny < leftPaddleRow + PADDLE_HEIGHT){
      ballDirX = 1;
      int hitPos = ny - leftPaddleRow;
      ballDirY = (PADDLE_HEIGHT==2) ? (hitPos==0 ? -1 : 1) : map(hitPos,0,PADDLE_HEIGHT-1,-1,1);
      nx = ballX + ballDirX;
      if (pongMoveInterval > 60) pongMoveInterval -= 6;
    } else {
      scoreR++;
      if (scoreR >= PONG_GAMEOVER_SCORE){ pongGameOverScreen(); return; }
      pongServe(true); return;
    }
  } else if (nx >= COLS-1){
    if (ny >= rightPaddleRow && ny < rightPaddleRow + PADDLE_HEIGHT){
      ballDirX = -1;
      int hitPos = ny - rightPaddleRow;
      ballDirY = (PADDLE_HEIGHT==2) ? (hitPos==0 ? -1 : 1) : map(hitPos,0,PADDLE_HEIGHT-1,-1,1);
      nx = ballX + ballDirX;
      if (pongMoveInterval > 60) pongMoveInterval -= 6;
    } else {
      scoreL++;
      if (scoreL >= PONG_GAMEOVER_SCORE){ pongGameOverScreen(); return; }
      pongServe(false); return;
    }
  }
  ballX = nx; ballY = ny;
  pongDrawAll();
}

// -------------------- Menu --------------------
void showMenu(){
  lcd.clear();
  lcd.setCursor(0,0); lcd.print("Select Game:");
  lcd.setCursor(0,1); lcd.print("<LEFT  >RIGHT");
  lcd.setCursor(0,2); lcd.print("LEFT = Snake");
  lcd.setCursor(0,3); lcd.print("RIGHT = Pong");
}

// -------------------- HC-05 (Serial1) with debug --------------------
const unsigned long BT_BAUD = 9600; // change if your HC-05 uses different baud
void btBegin(){ Serial1.begin(BT_BAUD); } // RX1=19, TX1=18
void btSend(const char *msg){ Serial1.print(msg); Serial1.print("\n"); }

// btUpdate reads Serial1, logs to USB Serial, and dispatches commands
void btUpdate() {
  while (Serial1.available()) {
    int c = Serial1.read();
    if (c <= 0) continue;
    // debug print (show decimal and char)
    Serial.print("[BT RX] "); Serial.print(c); Serial.print(" '");
    if (c >= 32 && c <= 126) Serial.print((char)c); else Serial.print('?');
    Serial.println("'");

    char ch = (char)c;
    if (ch >= 'a' && ch <= 'z') ch = ch - 'a' + 'A';

    // MENU commands
    if (mode == MODE_MENU) {
      if (ch == 'L' || ch == 'S') { mode = MODE_SNAKE; snakeSetup(); Serial.println("[BT] Start SNAKE"); btSend("SNAKE"); continue; }
      else if (ch == 'R' || ch == 'P') { mode = MODE_PONG; pongReset(); Serial.println("[BT] Start PONG"); btSend("PONG"); continue; }
    }
    // universal
    if (ch == 'M') { mode = MODE_MENU; showMenu(); Serial.println("[BT] MENU"); btSend("OK"); continue; }

    // route to game inputs
    if (mode == MODE_SNAKE) {
      if (ch == 'U') { if (snakeDir != 2) { snakeDir = 0; playShortBeep(); Serial.println("[BT] SNAKE UP"); btSend("OK"); } }
      else if (ch == 'D') { if (snakeDir != 0) { snakeDir = 2; playShortBeep(); Serial.println("[BT] SNAKE DOWN"); btSend("OK"); } }
      else if (ch == 'L') { if (snakeDir != 1) { snakeDir = 3; playShortBeep(); Serial.println("[BT] SNAKE LEFT"); btSend("OK"); } }
      else if (ch == 'R') { if (snakeDir != 3) { snakeDir = 1; playShortBeep(); Serial.println("[BT] SNAKE RIGHT"); btSend("OK"); } }
      continue;
    }

    if (mode == MODE_PONG) {
      if (ch == 'U') { leftPaddleRow = clampPaddleRow(leftPaddleRow - 1); playShortBeep(); pongDrawAll(); Serial.println("[BT] PONG L UP"); btSend("OK"); }
      else if (ch == 'D') { leftPaddleRow = clampPaddleRow(leftPaddleRow + 1); playShortBeep(); pongDrawAll(); Serial.println("[BT] PONG L DOWN"); btSend("OK"); }
      else if (ch == 'L') { rightPaddleRow = clampPaddleRow(rightPaddleRow - 1); playShortBeep(); pongDrawAll(); Serial.println("[BT] PONG R UP"); btSend("OK"); }
      else if (ch == 'R') { rightPaddleRow = clampPaddleRow(rightPaddleRow + 1); playShortBeep(); pongDrawAll(); Serial.println("[BT] PONG R DOWN"); btSend("OK"); }
      continue;
    }

    // If a game over screen: allow simple 'R' or 'M'
    if (snakeGameOver || pongGameOver) {
      if (ch == 'M') { mode = MODE_MENU; showMenu(); Serial.println("[BT] MENU"); btSend("OK"); }
      else if (ch == 'R') {
        if (snakeGameOver) { snakeSetup(); Serial.println("[BT] SNAKE RETRY"); btSend("SNAKE"); }
        if (pongGameOver) { pongReset(); Serial.println("[BT] PONG RETRY"); btSend("PONG"); }
      }
    }
  }
}

// -------------------- LEDs update --------------------
void updateLEDs() {
  // Default: both off
  bool green = false;
  bool red = false;

  if (mode == MODE_SNAKE) {
    if (!snakeGameOver) {
      // snake alive -> green
      green = true;
      red = false;
    } else {
      // snake dead -> red
      green = false;
      red = true;
    }
  } else if (mode == MODE_PONG) {
    if (!pongGameOver) {
      // compare scores while game running
      if (scoreR > scoreL) { green = true; red = false; }
      else if (scoreL > scoreR) { green = false; red = true; }
      else { green = false; red = false; } // tie -> both off
    } else {
      // on pong game over, you might keep the winner LED on:
      if (scoreR > scoreL) { green = true; red = false; }
      else if (scoreL > scoreR) { green = false; red = true; }
      else { green = false; red = false; }
    }
  } else {
    // menu or other modes: both off
    green = false; red = false;
  }

  digitalWrite(GREEN_LED_PIN, green ? HIGH : LOW);
  digitalWrite(RED_LED_PIN,   red ? HIGH : LOW);
}

// -------------------- Setup & Loop --------------------
void setup(){
  // USB serial for debug
  Serial.begin(115200);
  while (!Serial) {} // wait for USB serial on Due

  Serial.println("Starting Combined Snake+Pong sketch with HC-05 + LEDs...");

  lcd.begin(COLS, ROWS);

  pinMode(btnUpPin, INPUT_PULLUP);
  pinMode(btnDownPin, INPUT_PULLUP);
  pinMode(btnLeftPin, INPUT_PULLUP);
  pinMode(btnRightPin, INPUT_PULLUP);

  pinMode(buzzerPin, OUTPUT);
  digitalWrite(buzzerPin, LOW);
  buzzerEndAt = 0;

  // LED pins
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(RED_LED_PIN, OUTPUT);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(RED_LED_PIN, LOW);

  initBtn(0, btnUpPin);
  initBtn(1, btnDownPin);
  initBtn(2, btnLeftPin);
  initBtn(3, btnRightPin);

  randomSeed(analogRead(0));

  btBegin();   // start HC-05 Serial1
  Serial.print("Serial1 started at "); Serial.println(BT_BAUD);

  showMenu();
}

void loop(){
  updateDebounce();
  checkBuzzer();
  btUpdate(); // handle incoming HC-05 commands (and logs)

  // MENU handling
  if (mode == MODE_MENU){
    if (consumePress(2)){ playShortBeep(); mode = MODE_SNAKE; snakeSetup(); Serial.println("[BTN] LEFT->SNAKE"); updateLEDs(); return; } // LEFT
    else if (consumePress(3)){ playShortBeep(); mode = MODE_PONG; pongReset(); Serial.println("[BTN] RIGHT->PONG"); updateLEDs(); return; } // RIGHT
    updateLEDs();
    return;
  }

  // SNAKE
  if (mode == MODE_SNAKE){
    if (snakeGameOver){
      updateLEDs();
      if (consumePress(2)){ playShortBeep(); mode = MODE_MENU; showMenu(); Serial.println("[BTN] LEFT->MENU"); updateLEDs(); return; } // LEFT -> menu
      else if (consumePress(0) || consumePress(1) || consumePress(3)){ playShortBeep(); snakeSetup(); Serial.println("[BTN] RESTART SNAKE"); updateLEDs(); return; } // restart
      return;
    }
    if (consumePress(0)) { if (snakeDir != 2) { snakeDir = 0; playShortBeep(); Serial.println("[BTN] SNAKE UP"); updateLEDs(); } }
    else if (consumePress(1)) { if (snakeDir != 0) { snakeDir = 2; playShortBeep(); Serial.println("[BTN] SNAKE DOWN"); updateLEDs(); } }
    else if (consumePress(2)) { if (snakeDir != 1) { snakeDir = 3; playShortBeep(); Serial.println("[BTN] SNAKE LEFT"); updateLEDs(); } }
    else if (consumePress(3)) { if (snakeDir != 3) { snakeDir = 1; playShortBeep(); Serial.println("[BTN] SNAKE RIGHT"); updateLEDs(); } }

    if (millis() - snakeLastMove >= snakeMoveInterval){ snakeLastMove = millis(); snakeMove(); updateLEDs(); }
    return;
  }

  // PONG
  if (mode == MODE_PONG){
    if (pongGameOver){
      updateLEDs();
      if (consumePress(3)){ playShortBeep(); mode = MODE_MENU; showMenu(); Serial.println("[BTN] RIGHT->MENU"); updateLEDs(); return; } // RIGHT -> menu
      else if (consumePress(0) || consumePress(1) || consumePress(2)){ playShortBeep(); pongReset(); Serial.println("[BTN] RETRY PONG"); updateLEDs(); return; } // retry
      return;
    }
    if (consumePress(0)){ leftPaddleRow = clampPaddleRow(leftPaddleRow - 1); playShortBeep(); pongDrawAll(); Serial.println("[BTN] PONG L UP"); updateLEDs(); }
    if (consumePress(1)){ leftPaddleRow = clampPaddleRow(leftPaddleRow + 1); playShortBeep(); pongDrawAll(); Serial.println("[BTN] PONG L DOWN"); updateLEDs(); }
    if (consumePress(2)){ rightPaddleRow = clampPaddleRow(rightPaddleRow - 1); playShortBeep(); pongDrawAll(); Serial.println("[BTN] PONG R UP"); updateLEDs(); }
    if (consumePress(3)){ rightPaddleRow = clampPaddleRow(rightPaddleRow + 1); playShortBeep(); pongDrawAll(); Serial.println("[BTN] PONG R DOWN"); updateLEDs(); }

    if (millis() - pongLastMove >= pongMoveInterval){ pongLastMove = millis(); pongStep(); updateLEDs(); }
    return;
  }
}