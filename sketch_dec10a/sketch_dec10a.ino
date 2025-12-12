#include <Servo.h>

// 函数原型声明（修复作用域错误）
void resetArm();
void printCurrentPositions();
void moveServo(Servo &servo, int targetAngle);

// 定义5个舵机对象（对应机械臂的5个关节）
Servo servoBase;    // 底座旋转舵机
Servo servoArm1;    // 大臂舵机
Servo servoArm2;    // 小臂舵机
Servo servoWrist;   // 手腕旋转舵机
Servo servoGripper; // 夹爪舵机

// 舵机引脚映射（ESP8266 GPIO -> 扩展板引脚，使用项目推荐的PWM引脚）
const int PIN_BASE = 5;    // GPIO16 -> D0
const int PIN_ARM1 = 0;     // GPIO5 -> D1
const int PIN_ARM2 = 4;     // GPIO4 -> D2
const int PIN_WRIST = 16;   // GPIO14 -> D5
const int PIN_GRIPPER = 14; // GPIO12 -> D6 (修正为匹配注释和PWM推荐)


// 舵机初始位置（中立位置，可根据实际机械臂校准）
const int INIT_BASE = 90;    // 底座初始居中
const int INIT_ARM1 = 120;   // 大臂初始抬起
const int INIT_ARM2 = 90;    // 小臂初始水平
const int INIT_WRIST = 150;  // 手腕初始水平
const int INIT_GRIPPER = 90; // 夹爪初始张开（调整为你的打开位置）

// 握爪限位（防止过闭/过开）
const int GRIPPER_MIN = 30;  // 紧闭角度（根据测试调整）
const int GRIPPER_MAX = 120; // 全开角度

// 运动速度控制
const int MOVE_STEP = 1;
const int MOVE_DELAY = 20;   // 每步延迟（ms），为握爪稍慢以更稳

// 握爪刷新间隔（ms）
const unsigned long GRIPPER_REFRESH_INTERVAL = 500;

unsigned long lastGripperRefresh = 0;

void setup() {
  Serial.begin(115200);
  while (!Serial) {}
  Serial.println("Mechanical Arm Real-Time Control System Ready!");
  Serial.println("Commands (format: <servo> <angle>, angle 0-180):");
  Serial.println("  b <angle> - Set Base angle");
  Serial.println("  a1 <angle> - Set Arm1 angle");
  Serial.println("  a2 <angle> - Set Arm2 angle");
  Serial.println("  w <angle> - Set Wrist angle");
  Serial.println("  g <angle> - Set Gripper angle");
  Serial.println("  r - Reset to initial position");
  Serial.println("--------------------------------");

  servoBase.attach(PIN_BASE);
  servoArm1.attach(PIN_ARM1);
  servoArm2.attach(PIN_ARM2);
  servoWrist.attach(PIN_WRIST);
  servoGripper.attach(PIN_GRIPPER);

  resetArm();
  printCurrentPositions();
}

void loop() {
  if (Serial.available() > 0) {
    String cmd = Serial.readStringUntil('\n');
    cmd.trim(); // 去除空格和换行符

    // 根据指令执行对应操作
    if (cmd == "r") {
      Serial.println("Resetting to initial position");
      resetArm();
      printCurrentPositions();
    } else {
      int spacePos = cmd.indexOf(' ');
      if (spacePos != -1) {
        String servoId = cmd.substring(0, spacePos);
        String angleStr = cmd.substring(spacePos + 1);
        int targetAngle = angleStr.toInt();

        if (targetAngle >= 0 && targetAngle <= 180) {
          bool valid = true;
          if (servoId == "d") {
            Serial.print("Setting Base to ");
            Serial.println(targetAngle);
            moveServo(servoBase, targetAngle);
          } else if (servoId == "a") {
            Serial.print("Setting Arm1 to ");
            Serial.println(targetAngle);
            moveServo(servoArm1, targetAngle);
          } else if (servoId == "s") {
            Serial.print("Setting Arm2 to ");
            Serial.println(targetAngle);
            moveServo(servoArm2, targetAngle);
          } else if (servoId == "w") {
            Serial.print("Setting Wrist to ");
            Serial.println(targetAngle);
            moveServo(servoWrist, targetAngle);
          } else if (servoId == "g") {
            Serial.print("Setting Gripper to ");
            Serial.println(targetAngle);
            moveServo(servoGripper, targetAngle);
          } else {
            valid = false;
          }

          if (valid) {
            Serial.println("Movement completed!");
          } else {
            Serial.println("Invalid servo ID! Use: b/a1/a2/w/g");
          }
        } else {
          Serial.println("Invalid angle! Must be between 0 and 180.");
        }
      } else {
        Serial.println("Invalid command format! Use: <servo> <angle> or r");
      }
    }
  }

  // 周期刷新握爪位置以保持握力
  unsigned long currentMillis = millis();
  if (currentMillis - lastGripperRefresh >= GRIPPER_REFRESH_INTERVAL) {
    servoGripper.write(servoGripper.read());  // 重新写入当前角度
    lastGripperRefresh = currentMillis;
    Serial.println("Gripper position refreshed for stability.");
  }
}

/**
 * 重置机械臂到初始位置
 */
void resetArm() {
  moveServo(servoBase, INIT_BASE);
  moveServo(servoArm1, INIT_ARM1);
  moveServo(servoArm2, INIT_ARM2);
  moveServo(servoWrist, INIT_WRIST);
  moveServo(servoGripper, INIT_GRIPPER);
  Serial.println("Reset completed!");
}

/**
 * 打印所有舵机当前位置（新增优化，便于调试）
 */
void printCurrentPositions() {
  Serial.println("Current positions:");
  Serial.print("Base: "); Serial.println(servoBase.read());
  Serial.print("Arm1: "); Serial.println(servoArm1.read());
  Serial.print("Arm2: "); Serial.println(servoArm2.read());
  Serial.print("Wrist: "); Serial.println(servoWrist.read());
  Serial.print("Gripper: "); Serial.println(servoGripper.read());
  Serial.println("--------------------------------");
}

/**
 * 平稳移动单个舵机到目标角度
 * @param servo: 舵机对象
 * @param targetAngle: 目标角度（0-180）
 */
void moveServo(Servo &servo, int targetAngle) {
  if (&servo == &servoGripper) {
    targetAngle = max(GRIPPER_MIN, min(targetAngle, GRIPPER_MAX));  // 应用握爪限位
  }
  int currentAngle = servo.read();
  if (currentAngle < targetAngle) {
    for (int angle = currentAngle; angle <= targetAngle; angle += MOVE_STEP) {
      servo.write(angle);
      delay(MOVE_DELAY);
    }
  } else {
    for (int angle = currentAngle; angle >= targetAngle; angle -= MOVE_STEP) {
      servo.write(angle);
      delay(MOVE_DELAY);
    }
  }
  servo.write(targetAngle);  // 确保最终位置
}