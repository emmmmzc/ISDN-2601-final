#include <Servo.h>

// 函数原型声明（修复作用域错误）
void resetArm();
void printCurrentPositions();
void moveServo(Servo &servo, int targetAngle);
void adjustServoByDelta(Servo &servo, int &currentAngle, int delta, int minAngle, int maxAngle);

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


// 底座舵机扩展角度/脉宽（部分 270° 舵机需要大于 180° 的映射）
const int BASE_MIN_ANGLE = 0;     // 依据实际机械限制调整
const int BASE_MAX_ANGLE = 240;   // 如果是 180° 舵机请改回 180
const int BASE_MIN_US = 500;      // 根据舵机规格书/实测微调
const int BASE_MAX_US = 2500;     // 过大可能损坏舵机，务必谨慎

// 舵机初始位置（中立位置，可根据实际机械臂校准）
const int INIT_BASE = 90;    // 底座初始居中（可 >180，如果是 270° 舵机）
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
const int KEY_STEP = 5;      // 键盘微调步进角度

// 握爪刷新间隔（ms）
const unsigned long GRIPPER_REFRESH_INTERVAL = 500;

unsigned long lastGripperRefresh = 0;

// 记录每个舵机的当前逻辑角度（便于超 180° 的底座角度跟踪）
int currentBaseAngle = INIT_BASE;
int currentArm1Angle = INIT_ARM1;
int currentArm2Angle = INIT_ARM2;
int currentWristAngle = INIT_WRIST;
int currentGripperAngle = INIT_GRIPPER;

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
  Serial.println("Keyboard nudge (single key):");
  Serial.println("  q/e: Base -/+" + String(KEY_STEP));
  Serial.println("  w/s: Arm1 +/-(up/down)");
  Serial.println("  a/d: Arm2 -/+" + String(KEY_STEP));
  Serial.println("  z/c: Wrist -/+" + String(KEY_STEP));
  Serial.println("  x/v: Gripper -/+" + String(KEY_STEP));
  Serial.println("  p: print positions");
  Serial.println("--------------------------------");

  servoBase.attach(PIN_BASE, BASE_MIN_US, BASE_MAX_US);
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

    // 单键微调模式（无空格）
    if (cmd.length() == 1) {
      char k = cmd.charAt(0);
      switch (k) {
        case 'q': adjustServoByDelta(servoBase, currentBaseAngle, -KEY_STEP, BASE_MIN_ANGLE, BASE_MAX_ANGLE); break;
        case 'e': adjustServoByDelta(servoBase, currentBaseAngle,  KEY_STEP, BASE_MIN_ANGLE, BASE_MAX_ANGLE); break;
        case 'w': adjustServoByDelta(servoArm1, currentArm1Angle,  KEY_STEP, 0, 180); break;
        case 's': adjustServoByDelta(servoArm1, currentArm1Angle, -KEY_STEP, 0, 180); break;
        case 'a': adjustServoByDelta(servoArm2, currentArm2Angle, -KEY_STEP, 0, 180); break;
        case 'd': adjustServoByDelta(servoArm2, currentArm2Angle,  KEY_STEP, 0, 180); break;
        case 'z': adjustServoByDelta(servoWrist, currentWristAngle, -KEY_STEP, 0, 180); break;
        case 'c': adjustServoByDelta(servoWrist, currentWristAngle,  KEY_STEP, 0, 180); break;
        case 'x': adjustServoByDelta(servoGripper, currentGripperAngle, -KEY_STEP, GRIPPER_MIN, GRIPPER_MAX); break;
        case 'v': adjustServoByDelta(servoGripper, currentGripperAngle,  KEY_STEP, GRIPPER_MIN, GRIPPER_MAX); break;
        case 'p': printCurrentPositions(); break;
        case 'r': resetArm(); printCurrentPositions(); break;
        default: Serial.println("Unknown key"); break;
      }
    } else {
      // 文本指令模式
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

          // 为基座允许0-240，其他0-180
          int maxAngle = (servoId == "b") ? 240 : 180;
          if (targetAngle >= 0 && targetAngle <= maxAngle) {
            bool valid = true;
            if (servoId == "b") {  // 基座
              Serial.print("Setting Base to ");
              Serial.println(targetAngle);
              moveServo(servoBase, targetAngle);
            } else if (servoId == "a") {  // 大臂
              Serial.print("Setting Arm1 to ");
              Serial.println(targetAngle);
              moveServo(servoArm1, targetAngle);
            } else if (servoId == "s") {  // 小臂
              Serial.print("Setting Arm2 to ");
              Serial.println(targetAngle);
              moveServo(servoArm2, targetAngle);
            } else if (servoId == "w") {  // 手腕
              Serial.print("Setting Wrist to ");
              Serial.println(targetAngle);
              moveServo(servoWrist, targetAngle);
            } else if (servoId == "g") {  // 夹爪
              Serial.print("Setting Gripper to ");
              Serial.println(targetAngle);
              moveServo(servoGripper, targetAngle);
            } else {
              valid = false;
            }

            if (valid) {
              Serial.println("Movement completed!");
            } else {
              Serial.println("Invalid servo ID! Use: b/a/s/w/g");
            }
          } else {
            Serial.print("Invalid angle! Must be between 0 and ");
            Serial.println(maxAngle);
          }
        } else {
          Serial.println("Invalid command format! Use: <servo> <angle> or r");
        }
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
  Serial.print("Base: "); Serial.println(currentBaseAngle);
  Serial.print("Arm1: "); Serial.println(currentArm1Angle);
  Serial.print("Arm2: "); Serial.println(currentArm2Angle);
  Serial.print("Wrist: "); Serial.println(currentWristAngle);
  Serial.print("Gripper: "); Serial.println(currentGripperAngle);
  Serial.println("--------------------------------");
}

/**
 * 平稳移动单个舵机到目标角度
 * @param servo: 舵机对象
 * @param targetAngle: 目标角度（0-180）
 */
void moveServo(Servo &servo, int targetAngle) {
  // 选择对应的角度缓存，便于支持 >180 的底座
  int *currentAnglePtr = nullptr;
  if (&servo == &servoBase) currentAnglePtr = &currentBaseAngle;
  else if (&servo == &servoArm1) currentAnglePtr = &currentArm1Angle;
  else if (&servo == &servoArm2) currentAnglePtr = &currentArm2Angle;
  else if (&servo == &servoWrist) currentAnglePtr = &currentWristAngle;
  else if (&servo == &servoGripper) currentAnglePtr = &currentGripperAngle;

  if (&servo == &servoGripper) {
    targetAngle = max(GRIPPER_MIN, min(targetAngle, GRIPPER_MAX));  // 应用握爪限位
  } else if (&servo == &servoBase) {
    targetAngle = max(BASE_MIN_ANGLE, min(targetAngle, BASE_MAX_ANGLE));
  } else {
    targetAngle = max(0, min(targetAngle, 180));
  }

  int currentAngle = currentAnglePtr ? *currentAnglePtr : servo.read();

  auto writeAngle = [&](int angle) {
    if (&servo == &servoBase) {
      // 将 0-270 逻辑角度映射到脉宽，兼容 270° 底座舵机
      int us = map(angle, BASE_MIN_ANGLE, BASE_MAX_ANGLE, BASE_MIN_US, BASE_MAX_US);
      servo.writeMicroseconds(us);
    } else {
      servo.write(angle);
    }
  };

  if (currentAngle < targetAngle) {
    for (int angle = currentAngle; angle <= targetAngle; angle += MOVE_STEP) {
      writeAngle(angle);
      delay(MOVE_DELAY);
    }
  } else {
    for (int angle = currentAngle; angle >= targetAngle; angle -= MOVE_STEP) {
      writeAngle(angle);
      delay(MOVE_DELAY);
    }
  }
  writeAngle(targetAngle);  // 确保最终位置
  if (currentAnglePtr) *currentAnglePtr = targetAngle;
}

// 按增量微调舵机（键盘控制使用）
void adjustServoByDelta(Servo &servo, int &currentAngle, int delta, int minAngle, int maxAngle) {
  int target = currentAngle + delta;
  target = max(minAngle, min(target, maxAngle));
  moveServo(servo, target);
}