// ピアノ（１２音）＋ 出力波形（推定周波数 Hz）ベース3色LED表示プログラム
// 3色LED（カソードコモン想定）：5番=赤(高音域), 9番=緑(中音域), 10番=青(低音域)

const int speaker = 2; // スピーカーは2番ピン

// 鍵盤ボタンのピン番号（FaはA0、Soは1番へ移動済み）
const int btnDo1 = 6;
const int btnRe  = 7;
const int btnMi  = 8;
const int btnFa  = A0; // 9からA0に変更
const int btnSo  = 1;  // 10から1番（TX）に変更
const int btnRa  = 11;
const int btnSi  = 12;
const int btnDo2 = 13;

// 黒鍵ボタンのピン番号（A5〜A1ピンを使用）
const int btnDoEs = A5; // ド#
const int btnReEs = A4; // レ#
const int btnFaEs = A3; // ファ#
const int btnSoEs = A2; // ソ#
const int btnRaEs = A1; // ラ#

// 3色LED用PWMピン
const int ledRed   = 5;  // 高音域
const int ledGreen = 9;  // 中音域
const int ledBlue  = 10; // 低音域

// オクターブ切り替えボタンのピン
const int btnOctUp   = 3;
const int btnOctDown = 4;

// LEDが調べる周波数範囲（Hz）の下限と上限設定

const float RED_MIN_HZ   = 300.0f;  // 赤（高音）：下限周波数 [Hz] この値以上で赤が点灯し始める
const float RED_MAX_HZ   = 1000.0f; // 赤（高音）：上限周波数 [Hz] この値以上で赤が最大輝度になる

const float BLUE_MIN_HZ  = 65.0f;   // 青（低音）：下限周波数 [Hz] この値以下で青が最大輝度になる
const float BLUE_MAX_HZ  = 500.0f;  // 青（低音）：上限周波数 [Hz] この値以上で青が消灯に近づく

const float GREEN_MIN_HZ = 100.0f;  // 緑（中音）：下限周波数 [Hz] 中音域として反応し始める下限
const float GREEN_MAX_HZ = 500.0f;  // 緑（中音）：上限周波数 [Hz] 中音域として反応し終わる上限
// =========================================================

// オクターブ倍率（初期値1.0）
float octaveScale = 1.0;

// 音律のズレをなくすため、周期を小数点（float）で管理
float pDo1, pDoEs, pRe, pReEs, pMi, pFa, pFaEs, pSo, pSoEs, pRa, pRaEs, pSi, pDo2;

// 各音の現在の波形の位置（位相）を個別に管理する変数
float phaseDo1, phaseDoEs, phaseRe, phaseReEs, phaseMi, phaseFa, phaseFaEs, phaseSo, phaseSoEs, phaseRa, phaseRaEs, phaseSi, phaseDo2;

unsigned long lastMicros = 0; // 前回の時間を記録する変数
bool lastUpState   = HIGH;
bool lastDownState = HIGH;

// 出力波形（currentOutLevel）のみを観測する変数
int lastOutLevel = LOW;
unsigned long edgeCount = 0;        // 出力波形の反転（立ち上がり・立ち下がり）回数
unsigned long highSampleCount = 0;  // 出力がHIGHだったサンプル数
unsigned long totalSampleCount = 0; // 総サンプル数

// LED表示更新と残光用変数
unsigned long lastLedMillis = 0;
const unsigned long ledIntervalMs = 20;
float redLevel   = 0.0;
float greenLevel = 0.0;
float blueLevel  = 0.0;

// 完全に綺麗な比率（純正律）を保ったままオクターブ計算をおこなう関数
void updatePeriods() {
  pDo1 = 3822.33 / octaveScale;
  pRe  = 3404.83 / octaveScale;
  pMi  = 3033.98 / octaveScale;
  pFa  = 2863.69 / octaveScale;
  pSo  = 2551.02 / octaveScale;
  pRa  = 2272.73 / octaveScale;
  pSi  = 2024.70 / octaveScale;
  pDo2 = 1911.17 / octaveScale;

  pDoEs = 3604.90 / octaveScale; // ド#
  pReEs = 3211.31 / octaveScale; // レ#
  pFaEs = 2702.70 / octaveScale; // ファ#
  pSoEs = 2409.64 / octaveScale; // ソ#
  pRaEs = 2145.92 / octaveScale; // ラ#
}

// 出力波形の推定周波数（Hz）とHIGH比率からR/G/Bの目標値を更新
void updateLedFromOutputSignal() {
  unsigned long nowMs = millis();
  if (nowMs - lastLedMillis < ledIntervalMs) {
    return;
  }
  unsigned long elapsedMs = nowMs - lastLedMillis;
  lastLedMillis = nowMs;

  float targetRed   = 0.0f;
  float targetGreen = 0.0f;
  float targetBlue  = 0.0f;

  // 出力波形に反転（音が出ている信号変化）がある場合のみ点灯目標を計算
  if (edgeCount > 0 && totalSampleCount > 0) {
    // 1秒あたりの反転回数（矩形波1周期＝2反転なので、推定周波数[Hz] ＝ 反転回数/秒 ÷ 2）
    float edgesPerSec = (float)edgeCount * (1000.0f / (float)elapsedMs);
    float estFreqHz   = edgesPerSec / 2.0f;

    // 出力信号がHIGHになっている割合（0.0〜1.0）
    float highDuty = (float)highSampleCount / (float)totalSampleCount;

    // 赤（高音域）：RED_MIN_HZ 〜 RED_MAX_HZ の範囲で 0.0 〜 1.0 に変換
    float redSpan = max(1.0f, RED_MAX_HZ - RED_MIN_HZ); // 上限と下限の差（0除算防止）
    float highRatio = constrain((estFreqHz - RED_MIN_HZ) / redSpan, 0.0f, 1.0f);
    targetRed = highRatio * 255.0f;

    // 青（低音域）：BLUE_MIN_HZ 〜 BLUE_MAX_HZ の範囲で低いほど強く点灯
    float blueSpan = max(1.0f, BLUE_MAX_HZ - BLUE_MIN_HZ); // 上限と下限の差（0除算防止）
    float lowRatio = 1.0f - constrain((estFreqHz - BLUE_MIN_HZ) / blueSpan, 0.0f, 1.0f);
    targetBlue = lowRatio * 255.0f;

    // 緑（中音域）：GREEN_MIN_HZ 〜 GREEN_MAX_HZ の中心付近で山なりになるよう計算
    float greenCenter = (GREEN_MIN_HZ + GREEN_MAX_HZ) * 0.5f;
    float greenHalfSpan = max(1.0f, (GREEN_MAX_HZ - GREEN_MIN_HZ) * 0.5f);
    float midFreqBand = 1.0f - constrain(fabs(estFreqHz - greenCenter) / greenHalfSpan, 0.0f, 1.0f);
    float dutyActivity = constrain(highDuty * 1.4f, 0.0f, 1.0f);
    targetGreen = constrain((midFreqBand * 0.75f + dutyActivity * 0.35f) * 255.0f, 0.0f, 255.0f);
  }

  // 【残光・減衰の加減調整箇所】
  // riseFactor：立ち上がりの速さ（0.0〜1.0、大きいほど速く点灯）
  // fallFactor：減衰の速さ（0.0〜1.0未満、大きいほど残光が長く残る）
  const float riseFactor = 0.55f;
  const float fallFactor = 0.82f;

  redLevel   = (targetRed   > redLevel)   ? (redLevel   + (targetRed   - redLevel)   * riseFactor) : (redLevel   * fallFactor);
  greenLevel = (targetGreen > greenLevel) ? (greenLevel + (targetGreen - greenLevel) * riseFactor) : (greenLevel * fallFactor);
  blueLevel  = (targetBlue  > blueLevel)  ? (blueLevel  + (targetBlue  - blueLevel)  * riseFactor) : (blueLevel  * fallFactor);

  // アノードコモンの3色LEDを使う場合は 255 - (int)... に変更してください
  analogWrite(ledRed,   (int)constrain(redLevel,   0, 255));
  analogWrite(ledGreen, (int)constrain(greenLevel, 0, 255));
  analogWrite(ledBlue,  (int)constrain(blueLevel,  0, 255));

  // 観測カウンタをリセット
  edgeCount = 0;
  highSampleCount = 0;
  totalSampleCount = 0;
}

void setup() {
  pinMode(speaker, OUTPUT);

  pinMode(ledRed, OUTPUT);
  pinMode(ledGreen, OUTPUT);
  pinMode(ledBlue, OUTPUT);
  analogWrite(ledRed, 0);
  analogWrite(ledGreen, 0);
  analogWrite(ledBlue, 0);

  for (int pin = 6; pin <= 13; pin++) {
    if (pin != 9 && pin != 10) { // 9番・10番はLED PWMピンへ変更済み
      pinMode(pin, INPUT_PULLUP);
    }
  }
  pinMode(btnFa, INPUT_PULLUP); // A0をプルアップ入力に設定
  pinMode(btnSo, INPUT_PULLUP); // 1番をプルアップ入力に設定

  for (int pin = A1; pin <= A5; pin++) {
    pinMode(pin, INPUT_PULLUP);
  }
  pinMode(btnOctUp, INPUT_PULLUP);
  pinMode(btnOctDown, INPUT_PULLUP);

  updatePeriods();
  lastMicros = micros();
  lastLedMillis = millis();
}

void loop() {
  unsigned long currentMicros = micros();
  // 前回のループから「何マイクロ秒」経過したかの差分だけを計算（巻き戻りも自動相殺される）
  float deltaTime = (float)(currentMicros - lastMicros);
  lastMicros = currentMicros;

  // オクターブ切り替えボタンの判定
  bool currentUpState   = digitalRead(btnOctUp);
  bool currentDownState = digitalRead(btnOctDown);

  if (currentUpState == LOW && lastUpState == HIGH) {
    if (octaveScale < 2.0) { //最大値★
      octaveScale = octaveScale * 2.0;
      updatePeriods();
    }
    delay(50);
  }
  lastUpState = currentUpState;

  if (currentDownState == LOW && lastDownState == HIGH) {
    if (octaveScale > 0.25) { //最小値★
      octaveScale = octaveScale / 2.0;
      updatePeriods();
    }
    delay(50);
  }
  lastDownState = currentDownState;

  // 各音の波形計算（差分を足し算して進めていく方式）
  int signalSum = 0;
  int activeNotes = 0;

  // 白鍵
  if (digitalRead(btnDo1) == LOW) { phaseDo1 = fmod(phaseDo1 + deltaTime, pDo1); signalSum += (phaseDo1 < pDo1 / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnRe)  == LOW) { phaseRe  = fmod(phaseRe  + deltaTime, pRe ); signalSum += (phaseRe  < pRe  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnMi)  == LOW) { phaseMi  = fmod(phaseMi  + deltaTime, pMi ); signalSum += (phaseMi  < pMi  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnFa)  == LOW) { phaseFa  = fmod(phaseFa  + deltaTime, pFa ); signalSum += (phaseFa  < pFa  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnSo)  == LOW) { phaseSo  = fmod(phaseSo  + deltaTime, pSo ); signalSum += (phaseSo  < pSo  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnRa)  == LOW) { phaseRa  = fmod(phaseRa  + deltaTime, pRa ); signalSum += (phaseRa  < pRa  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnSi)  == LOW) { phaseSi  = fmod(phaseSi  + deltaTime, pSi ); signalSum += (phaseSi  < pSi  / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnDo2) == LOW) { phaseDo2 = fmod(phaseDo2 + deltaTime, pDo2); signalSum += (phaseDo2 < pDo2 / 2.0) ? 1 : 0; activeNotes++; }

  // 黒鍵
  if (digitalRead(btnDoEs) == LOW) { phaseDoEs = fmod(phaseDoEs + deltaTime, pDoEs); signalSum += (phaseDoEs < pDoEs / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnReEs) == LOW) { phaseReEs = fmod(phaseReEs + deltaTime, pReEs); signalSum += (phaseReEs < pReEs / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnFaEs) == LOW) { phaseFaEs = fmod(phaseFaEs + deltaTime, pFaEs); signalSum += (phaseFaEs < pFaEs / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnSoEs) == LOW) { phaseSoEs = fmod(phaseSoEs + deltaTime, pSoEs); signalSum += (phaseSoEs < pSoEs / 2.0) ? 1 : 0; activeNotes++; }
  if (digitalRead(btnRaEs) == LOW) { phaseRaEs = fmod(phaseRaEs + deltaTime, pRaEs); signalSum += (phaseRaEs < pRaEs / 2.0) ? 1 : 0; activeNotes++; }

  // スピーカー出力処理
  int currentOutLevel = LOW;
  if (activeNotes > 0) {
    if (signalSum >= (activeNotes + 1) / 2) {
      currentOutLevel = HIGH;
    } else {
      currentOutLevel = LOW;
    }
  } else {
    currentOutLevel = LOW;
  }
  digitalWrite(speaker, currentOutLevel);

  // 出力波形の反転回数とHIGH比率のみを集計
  if (currentOutLevel != lastOutLevel) {
    edgeCount++;
    lastOutLevel = currentOutLevel;
  }
  if (currentOutLevel == HIGH) {
    highSampleCount++;
  }
  totalSampleCount++;

  // 一定間隔で出力波形の集計結果から3色LEDを更新
  updateLedFromOutputSignal();
}