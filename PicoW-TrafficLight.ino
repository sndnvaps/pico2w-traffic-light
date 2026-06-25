#include <BLE.h>

BLEServiceUART uart;
bool is_connected = false;

// 引脚定义
#define BOARD_LED LED_BUILTIN
#define RED_LED_PIN 6     //红色LED
#define YELLOW_LED_PIN 7  //黄色LED
#define GREEN_LED_PIN 8   //绿色LED

// 普通状态
bool redState = false;
bool yellowState = false;
bool greenState = false;
bool blinkEnabled = false;

// 闪烁控制
unsigned long lastBlinkTime = 0;
const unsigned long blinkInterval = 150;  //闪烁间距为150ms
bool blinkOn = false;

// 循环模式相关
bool cycleMode = false;
int cycleStep = 0;  // 0:红灯亮,1:灭,2:黄灯亮,3:灭,4:绿灯亮,5:灭
unsigned long cycleLastTime = 0;
const unsigned long CYCLE_INTERVAL = 120;  // 每个阶段持续时间（120ms）

void resetLEDs();

class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    Serial.println("[BLE] Device Connected.");
    is_connected = true;
  }

  void onDisconnect(BLEServer* pServer) override {
    Serial.println("[BLE] Device Disconnected.");
    is_connected = false;
    resetLEDs();  // 断开时重置（同时退出循环模式）
    BLE.startAdvertising();
  }
};

// 重置所有 LED 到关闭状态，并退出循环模式
void resetLEDs() {
  cycleMode = false;
  redState = false;
  greenState = false;
  yellowState = false;
  blinkEnabled = false;
  blinkOn = false;
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(YELLOW_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, LOW);

  Serial.println("[LED] All LEDs reset to OFF");
}

// 上电自检，依次点亮和关闭,红，黄，绿
void test_traffic_light() {
  static bool tested = false;
  if (!tested) {
    tested = true;
    digitalWrite(RED_LED_PIN, HIGH);
    delay(100);
    digitalWrite(RED_LED_PIN, LOW);
    delay(100);
    digitalWrite(YELLOW_LED_PIN, HIGH);
    delay(100);
    digitalWrite(YELLOW_LED_PIN, LOW);
    delay(100);
    digitalWrite(GREEN_LED_PIN, HIGH);
    delay(100);
    digitalWrite(GREEN_LED_PIN, LOW);
    delay(100);
  }
}

// 根据普通状态和闪烁标志更新三个 LED（循环模式下不生效）
void updateLEDs() {
  if (cycleMode) return;  // 循环模式下由 applyCycleStep 控制

  bool r, g, y;
  if (blinkEnabled) {
    r = redState ? blinkOn : false;
    y = yellowState ? blinkOn : false;
    g = greenState ? blinkOn : false;
  } else {
    r = redState;
    y = yellowState;
    g = greenState;
  }
  digitalWrite(RED_LED_PIN, r ? HIGH : LOW);
  digitalWrite(YELLOW_LED_PIN, y ? HIGH : LOW);
  digitalWrite(GREEN_LED_PIN, g ? HIGH : LOW);
}

// 根据循环步骤设置 LED（先全灭，再点亮对应灯）
void applyCycleStep() {
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(YELLOW_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, LOW);

  switch (cycleStep) {
    case 0:
      digitalWrite(RED_LED_PIN, HIGH);
      break;
    case 2:
      digitalWrite(YELLOW_LED_PIN, HIGH);
      break;
    case 4:
      digitalWrite(GREEN_LED_PIN, HIGH);
      break;
    default:
      break;  // 步骤1,3,5: 全灭
  }
}

// 解析 4 位命令
void parseCommand(const char* cmd) {
  size_t len = strlen(cmd);
  if (len != 4) {
    uart.println("len!=4");
    Serial.println("ERROR: Invalid format (length != 4)");
    return;  //不退出循环模式
  }
  for (size_t i = 0; i < 4; i++) {
    char c = cmd[i];
    if (c != '0' && c != '1') {
      uart.println("not 0/1");
      Serial.println("ERROR: Invalid format (character not 0/1)");
      return;  //不退出循环模式
    }
  }

  // 只有有效命令才会执行到这里，此时才退出循环模式（如果正在运行）
  if (cycleMode) {
    cycleMode = false;
    Serial.println("[Cycle] Exited cycle mode");
  }

  // 检查是否为循环模式命令 "0001"
  if (strcmp(cmd, "0001") == 0) {
    // 进入循环模式
    cycleMode = true;
    cycleStep = 0;
    cycleLastTime = millis();
    applyCycleStep();  // 立即点亮红灯
    uart.println("Cycle M");
    Serial.println("OK - Enter cycle mode (R->Y->G)");
    return;
  }

  // 普通命令解析
  redState = (cmd[0] == '1');
  yellowState = (cmd[1] == '1');
  greenState = (cmd[2] == '1');
  blinkEnabled = (cmd[3] == '1');

  updateLEDs();  // 此时 cycleMode 为 false

  uart.println("OK");
  Serial.print("OK - R=");
  Serial.print(redState);
  Serial.print(" Y=");
  Serial.print(yellowState);
  Serial.print(" G=");
  Serial.print(greenState);
  Serial.print(" Blink=");
  Serial.println(blinkEnabled);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(YELLOW_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(BOARD_LED, OUTPUT);

  Serial.println("Pico W BLE TrafficLight (4-bit command mode + cycle mode)");
  test_traffic_light();

  lastBlinkTime = millis();

  BLE.begin("CodeLite");
  BLE.server()->setCallbacks(new MyServerCallbacks());
  BLE.server()->addService(&uart);
  BLE.startAdvertising();
  uart.setAutoflush(50);
}

void loop() {
  // 板载 LED 连接状态指示
  if (!is_connected) {
    if (millis() % 500 < 250) {
      digitalWrite(BOARD_LED, HIGH);
    } else {
      digitalWrite(BOARD_LED, LOW);
    }
  } else {
    digitalWrite(BOARD_LED, HIGH);
  }

  // 蓝牙串口数据处理
  if (uart.available()) {
    char buffer[7];
    size_t len = uart.readBytesUntil('\n', buffer, sizeof(buffer) - 1);
    buffer[len] = '\0';

    // 去除末尾的 \r 或空格
    size_t end = len;
    while (end > 0 && (buffer[end - 1] == '\r' || buffer[end - 1] == ' ' || buffer[end - 1] == '\n')) {
      end--;
    }
    buffer[end] = '\0';

    Serial.print("Received: ");
    Serial.println(buffer);
    parseCommand(buffer);
  }

  // 循环模式处理
  if (cycleMode) {
    unsigned long now = millis();
    if (now - cycleLastTime >= CYCLE_INTERVAL) {
      cycleLastTime = now;
      cycleStep++;
      if (cycleStep >= 6) {
        cycleStep = 0;  // 循环
      }
      applyCycleStep();
    }
  } else {
    // 普通闪烁逻辑（仅当不处于循环模式时）
    if (blinkEnabled) {
      unsigned long now = millis();
      if (now - lastBlinkTime >= blinkInterval) {
        lastBlinkTime = now;
        blinkOn = !blinkOn;
        updateLEDs();
      }
    }
  }
}
