// モーター1個のPWM試験(段階1)。ボード: Seeed nRF52 Boards の XIAO nRF52840 Sense
// 回路と手順: docs/motor-driver.md
//
// シリアル(115200bps、改行あり)で指令する。
//   0〜100 : デューティ(%)
//   s      : 即停止(改行は不要)
// 範囲外や数字以外は即停止。5秒間指令がなければ停止。

#include <Adafruit_TinyUSB.h>  // Serial(USB)に必要

const uint8_t  MOTOR_PIN = D0;
const uint16_t PWM_TOP   = 800;            // 16MHz / 800 = 20kHz
const uint32_t TIMEOUT_MS = 5000;          // 指令がないときに止めるまでの時間
const uint32_t RAMP_STEP_MS = 20;          // 1%変えるのにかける時間(0→100%で約2秒)
const uint32_t LINE_GAP_MS = 100;          // sの後、改行なしでこれだけ空いたら行を区切る

int targetDuty = 0;    // 指令値(%)
int currentDuty = 0;   // 出力値(%)
uint32_t lastCommandMs = 0;
uint32_t lastRampMs = 0;
uint32_t lastCharMs = 0;

char line[4];          // 最大3桁
uint8_t len = 0;
bool badLine = false;  // 不正な文字や長すぎる行

void writeDuty(int percent) {
  HwPWM0.writePin(MOTOR_PIN, (uint32_t)percent * PWM_TOP / 100);
}

void stopNow() {
  targetDuty = 0;
  currentDuty = 0;
  writeDuty(0);
}

void handleLine() {
  if (len == 0 && !badLine) return;  // 空行(CR+LFなど)は無視
  lastCommandMs = millis();

  int value = -1;
  if (!badLine) {
    line[len] = '\0';
    value = atoi(line);
  }
  if (value < 0 || value > 100) {
    stopNow();
    Serial.println("NG: 停止しました(0〜100 か s)");
  } else {
    targetDuty = value;
    Serial.print("目標デューティ(%): ");
    Serial.println(value);
  }
}

void readSerial() {
  // 行の途中で間が空いたら、sの後の読み捨てを解除する
  if (badLine && len == 0 && millis() - lastCharMs > LINE_GAP_MS) badLine = false;

  while (Serial.available() > 0) {
    char c = Serial.read();
    lastCharMs = millis();

    if (c == 's' || c == 'S') {
      stopNow();
      len = 0;
      badLine = true;  // 同じ行の残りは実行しない
      Serial.println("停止");
    } else if (c == '\r' || c == '\n') {
      if (!(badLine && len == 0)) handleLine();
      len = 0;
      badLine = false;
    } else if (c >= '0' && c <= '9' && len < sizeof(line) - 1) {
      line[len++] = c;
    } else {
      stopNow();
      if (len == 0) len = 1, line[0] = 'x';  // 改行時にNGを表示する
      badLine = true;
    }
  }
}

void setup() {
  // 起動直後は出力をLOWにする
  pinMode(MOTOR_PIN, OUTPUT);
  digitalWrite(MOTOR_PIN, LOW);

  HwPWM0.addPin(MOTOR_PIN);
  HwPWM0.setClockDiv(PWM_PRESCALER_PRESCALER_DIV_1);  // 16MHz
  HwPWM0.setMaxValue(PWM_TOP);
  HwPWM0.begin();
  writeDuty(0);

  // addPinがピンを標準ドライブに設定するので、その後でhigh driveにする
  pinMode(MOTOR_PIN, OUTPUT_H0H1);

  Serial.begin(115200);
}

void loop() {
  readSerial();

  uint32_t now = millis();
  if ((targetDuty > 0 || currentDuty > 0) && now - lastCommandMs >= TIMEOUT_MS) {
    stopNow();
    Serial.println("時間切れで停止");
  }

  // 傾斜をかけて目標に近づける
  if (now - lastRampMs >= RAMP_STEP_MS) {
    lastRampMs = now;
    if (currentDuty != targetDuty) {
      currentDuty += (targetDuty > currentDuty) ? 1 : -1;
      writeDuty(currentDuty);
    }
  }
}
