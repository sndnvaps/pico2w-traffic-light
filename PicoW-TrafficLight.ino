#include <BLE.h>

BLEServiceUART uart;
bool is_connected = false;

// 引脚定义（使用 #define）
#define BOARD_LED    LED_BUILTIN
#define RED_LED_PIN  6
#define GREEN_LED_PIN 7
#define YELLOW_LED_PIN 8

// 当前 LED 状态
bool redState = false;
bool greenState = false;
bool yellowState = false;
bool blinkEnabled = false;

// 闪烁控制
unsigned long lastBlinkTime = 0;
const unsigned long blinkInterval = 500;
bool blinkOn = false;

void resetLEDs();

class MyServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer* pServer) override {
    Serial.println("[BLE] Device Connected.");
    is_connected = true;
  }
  void onDisconnect(BLEServer* pServer) override {
    Serial.println("[BLE] Device Disconnected.");
    is_connected = false;
    resetLEDs();           // ① 断开时重置 LED
    BLE.startAdvertising();
  }
};

// 重置所有 LED 到关闭状态
void resetLEDs() {
  redState = false;
  greenState = false;
  yellowState = false;
  blinkEnabled = false;
  blinkOn = false;
  digitalWrite(RED_LED_PIN, LOW);
  digitalWrite(GREEN_LED_PIN, LOW);
  digitalWrite(YELLOW_LED_PIN, LOW);
  Serial.println("[LED] All LEDs reset to OFF");
}

// 上电自检：依次点亮各 LED 一次
void test_traffic_light() {
  static bool tested = false;   // 改为静态局部变量
  if (!tested) {
    tested = true;
    digitalWrite(RED_LED_PIN, HIGH);
    delay(100);
    digitalWrite(RED_LED_PIN, LOW);
    delay(100);
    digitalWrite(GREEN_LED_PIN, HIGH);
    delay(100);
    digitalWrite(GREEN_LED_PIN, LOW);
    delay(100);
    digitalWrite(YELLOW_LED_PIN, HIGH);
    delay(100);
    digitalWrite(YELLOW_LED_PIN, LOW);
    delay(100);
  }
}

// 根据当前状态和闪烁标志更新三个 LED 的 GPIO
void updateLEDs() {
  bool r, g, y;
  if (blinkEnabled) {
    r = redState ? blinkOn : false;
    g = greenState ? blinkOn : false;
    y = yellowState ? blinkOn : false;
  } else {
    r = redState;
    g = greenState;
    y = yellowState;
  }
  digitalWrite(RED_LED_PIN, r ? HIGH : LOW);
  digitalWrite(GREEN_LED_PIN, g ? HIGH : LOW);
  digitalWrite(YELLOW_LED_PIN, y ? HIGH : LOW);
}

// 解析 4 位命令（使用 char 数组代替 String，避免堆碎片）
void parseCommand(const char* cmd) {
  size_t len = strlen(cmd);
  if (len != 4) {
    //蓝牙反馈错误命令长度
    uart.println("ERROR: Invalid format(length != 4)");  // ② 蓝牙错误反馈
    Serial.println("ERROR: Invalid format (length != 4)");
    return;
  }
  for (size_t i = 0; i < 4; i++) {
    char c = cmd[i];
    if (c != '0' && c != '1') {

      uart.println("ERROR: Invalid format"); // ②
      Serial.println("ERROR: Invalid format (character not 0/1)");
      return;
    }
  }

  redState = (cmd[0] == '1');
  greenState = (cmd[1] == '1');
  yellowState = (cmd[2] == '1');
  blinkEnabled = (cmd[3] == '1');

  updateLEDs();

  // 蓝牙成功反馈
  uart.println("OK");  // ②
  //usb串口反馈
  Serial.print("OK - R=");
  Serial.print(redState);
  Serial.print(" G=");
  Serial.print(greenState);
  Serial.print(" Y=");
  Serial.print(yellowState);
  Serial.print(" Blink=");
  Serial.println(blinkEnabled);
}

void setup() {
  Serial.begin(115200);
  delay(1000);

  pinMode(RED_LED_PIN, OUTPUT);
  pinMode(GREEN_LED_PIN, OUTPUT);
  pinMode(YELLOW_LED_PIN, OUTPUT);
  pinMode(BOARD_LED, OUTPUT);

  Serial.println("PicoBLE TrafficLight (4-bit command mode)");
  test_traffic_light();

  // 初始化闪烁基准时间，避免首次触发
  lastBlinkTime = millis();

  BLE.begin("PicoBLE.TrafficLight");
  BLE.server()->setCallbacks(new MyServerCallbacks());
  BLE.server()->addService(&uart);
  BLE.startAdvertising();
  uart.setAutoflush(50);
}

void loop() {
  // 未连接时板载 LED 闪烁
  if (!is_connected) {
    if (millis() % 500 < 250) {
      digitalWrite(BOARD_LED, HIGH);
    } else {
      digitalWrite(BOARD_LED, LOW);
    }
  } else {
    // 连接后关闭板载 LED（可根据需要调整）
    digitalWrite(BOARD_LED, LOW);
  }

  // 蓝牙串口数据处理（使用 char 数组接收）
  if (uart.available()) {
    // 读取最多 10 个字符（命令最多 4 个 + 换行等）
    char buffer[10];
    size_t len = uart.readBytesUntil('\n', buffer, sizeof(buffer) - 1);
    buffer[len] = '\0';   // 确保字符串结束

    // 去除末尾的 \r 或空格
    size_t end = len;
    while (end > 0 && (buffer[end-1] == '\r' || buffer[end-1] == ' ' || buffer[end-1] == '\n')) {
      end--;
    }
    buffer[end] = '\0';

    Serial.print("Received: ");
    Serial.println(buffer);
    parseCommand(buffer);
  }

  // 闪烁逻辑
  if (blinkEnabled) {
    unsigned long now = millis();
    if (now - lastBlinkTime >= blinkInterval) {
      lastBlinkTime = now;
      blinkOn = !blinkOn;
      updateLEDs();
    }
  }
}
