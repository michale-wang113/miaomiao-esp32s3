// =============================================================================
//  mcp_servo_tools.cc  —  把舵机接进小智 MCP 体系（就是"语音控舵机"的接口层）
//
//  固件现状（逆向确认）：16 个 MCP 工具已在册，无舵机。
//  本文件补上 5 个工具，注册进 McpServer 后，云端的 LLM 就能自己调用它们。
//
//  [2026-12-11] 本设备装的是 S90 无角度限制（360° 连续旋转）电机 ×2，
//  左右镜像安装作驱动轮，因此**主接口是四方向运动** self.servo.move：
//    "往前走两秒"   → self.servo.move(action="forward", speed=60, duration_ms=2000)
//    "后退"         → self.servo.move(action="backward")
//    "向右转"       → self.servo.move(action="right")
//    "向左转"       → self.servo.move(action="left")
//    "停下来"       → self.servo.move(action="stop")
//  角度类工具（set/action）在连续旋转模式下会被拒绝，避免电机误转。
// =============================================================================

#include <cstdio>
#include <string>

#include <esp_log.h>

#include "mcp_server.h"
#include "servo_controller.h"

// 在板型类的 Initialize() 末尾（McpServer 已启动之后）调用一次
void RegisterServoTools() {
    auto& servo = ServoController::GetInstance();

    // -------------------------------------------------------------------------
    // 1) 精确控制：角度 + 时长
    //    这是本次改造的核心工具。duration_ms 让"慢慢转"变成物理上真的慢转。
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.set",
        "【本设备不适用】本机是无角度限制的连续旋转电机，请用 self.servo.move。"
        "控制舵机转到指定角度（仅定位模式舵机可用）。"
        "index: 0=左舵机, 1=右舵机, -1=两个一起；"
        "angle: 目标角度 0-180 度（90 为正前方）；"
        "duration_ms: 转动耗时毫秒数，越大转得越慢。"
        "用户说'慢慢转'时用 2000-4000；说'快点'时用 200-400；默认 500。",
        PropertyList({
            Property("index",       kPropertyTypeInteger, 0,   -1, 1),
            Property("angle",       kPropertyTypeInteger, SERVO_CENTER_ANGLE, SERVO_MIN_ANGLE, SERVO_MAX_ANGLE),
            Property("duration_ms", kPropertyTypeInteger, 500, 0,  10000),
        }),
        [&servo](const PropertyList& p) -> ReturnValue {
            int index = p["index"].value<int>();
            int angle = p["angle"].value<int>();
            int ms    = p["duration_ms"].value<int>();
            if (!servo.MoveTo(index, angle, ms)) {
                return std::string("舵机未就绪，请检查供电");
            }
            return true;
        });

    // -------------------------------------------------------------------------
    // 2) 预设动作：语义化指令，比让 LLM 自己算角度更稳
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.action",
        "【本设备不适用】本机是无角度限制的连续旋转电机，请用 self.servo.move。"
        "执行预设舵机动作（仅定位模式舵机可用）。name 可选："
        "nod(点头)、shake(摇头)、wave(招手)、happy(开心)、"
        "angry(生气)、sleepy(犯困)、forward(前倾)、backward(后仰)、center(回正)。"
        "speed: 速度百分比，100 为正常，50 为慢速，200 为快速。",
        PropertyList({
            Property("name",  kPropertyTypeString,  std::string("nod")),
            Property("speed", kPropertyTypeInteger, 100, 10, 200),
        }),
        [&servo](const PropertyList& p) -> ReturnValue {
            std::string name = p["name"].value<std::string>();
            int speed = p["speed"].value<int>();
            if (!servo.RunAction(name, speed)) {
                return std::string("未知动作: " + name);
            }
            return true;
        });

    // -------------------------------------------------------------------------
    // 3) 四方向运动（本设备的核心工具）
    //    左右电机镜像安装，方向组合由 config.h 的运动表固定：
    //      前进 左顺右逆 | 后退 左逆右顺 | 右转 左顺右不动 | 左转 左不动右逆
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.move",
        "让机器人移动。action 可选：forward(前进)、backward(后退)、"
        "left(左转)、right(右转)、stop(立即停止)。\n"
        "speed: 速度 0-100，默认 60；\n"
        "duration_ms: 持续毫秒，0 表示一直走直到收到 stop，默认 2000。\n"
        "例：'往前走两秒' → action=forward, duration_ms=2000。",
        PropertyList({
            Property("action",      kPropertyTypeString,  std::string("forward")),
            Property("speed",       kPropertyTypeInteger, 60,  0, 100),
            Property("duration_ms", kPropertyTypeInteger, 2000, 0, 60000),
        }),
        [&servo](const PropertyList& p) -> ReturnValue {
            std::string a = p["action"].value<std::string>();
            int speed = p["speed"].value<int>();
            int ms    = p["duration_ms"].value<int>();
            using Motion = ServoController::Motion;
            Motion m;
            if      (a == "forward"  || a == "前进") m = Motion::kForward;
            else if (a == "backward" || a == "后退") m = Motion::kBackward;
            else if (a == "left"     || a == "左转") m = Motion::kLeft;
            else if (a == "right"    || a == "右转") m = Motion::kRight;
            else if (a == "stop"     || a == "停止" || a == "停") m = Motion::kStop;
            else return std::string("未知动作，可用: forward/backward/left/right/stop");
            if (!servo.Move(m, speed, ms)) {
                return std::string("电机未就绪或不处于连续旋转模式");
            }
            return std::string("正在") + servo.CurrentMotionName();
        });

    // 兼容旧指令：单电机按顺/逆时针旋转（+1=顺时针 -1=逆时针 0=停）
    McpServer::GetInstance().AddTool(
        "self.servo.spin",
        "单独控制某一个电机旋转（调试用，日常请用 self.servo.move）。"
        "index: 0=左电机, 1=右电机；direction: 1=顺时针, -1=逆时针, 0=停止；"
        "speed: 0-100；duration_ms: 0 表示一直转。",
        PropertyList({
            Property("index",       kPropertyTypeInteger, 0,   0, 1),
            Property("direction",   kPropertyTypeInteger, 1,  -1, 1),
            Property("speed",       kPropertyTypeInteger, 60,  0, 100),
            Property("duration_ms", kPropertyTypeInteger, 1000, 0, 60000),
        }),
        [&servo](const PropertyList& p) -> ReturnValue {
            if (!servo.Drive(p["index"].value<int>(), p["direction"].value<int>(),
                             p["speed"].value<int>(), p["duration_ms"].value<int>())) {
                return std::string("电机未就绪或不处于连续旋转模式");
            }
            return true;
        });

    // -------------------------------------------------------------------------
    // 3.5) 极性翻转：若实测"前进/后退"整体反过来（顺逆时针定义相反），
    //      说"把电机方向反过来"即可调用，无需重新编译固件
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.polarity",
        "翻转电机旋转方向（仅当实测前进/后退整体相反、或左右装反时使用）。"
        "调用后两个电机的极性同时取反并立即停止；日常运动不需要调用。",
        PropertyList(),
        [&servo](const PropertyList&) -> ReturnValue {
            if (!servo.FlipPolarity()) return std::string("电机未就绪");
            return std::string("电机方向已翻转，请再试一次前进");
        });

    // -------------------------------------------------------------------------
    // 4) 模式切换：定位模式（角度）↔ 连续转动模式（前进/后退）
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.mode",
        "切换舵机工作模式（本机 S90 无限位，开机默认已是连续转动模式，一般无需调用）。"
        "continuous=true 为连续转动模式（配合 self.servo.move 四方向运动）；"
        "continuous=false 为定位模式（本机不适用）。\n"
        "index: 0=左舵机, 1=右舵机, -1=两个一起。",
        PropertyList({
            Property("index",      kPropertyTypeInteger, 0, -1, 1),
            Property("continuous", kPropertyTypeBoolean, false),
        }),
        [&servo](const PropertyList& p) -> ReturnValue {
            int index = p["index"].value<int>();
            bool cont = p["continuous"].value<bool>();
            bool ok = true;
            if (index == -1) {
                ok = servo.SetContinuous(0, cont) && servo.SetContinuous(1, cont);
            } else {
                ok = servo.SetContinuous(index, cont);
            }
            if (!ok) return std::string("切换失败");
            return true;
        });

    // -------------------------------------------------------------------------
    // 5) 状态查询：让 LLM 回答"你的头现在朝哪"
    // -------------------------------------------------------------------------
    McpServer::GetInstance().AddTool(
        "self.servo.get",
        "读取舵机状态（当前角度与工作模式）。",
        PropertyList(),
        [&servo](const PropertyList&) -> ReturnValue {
            char buf[128];
            snprintf(buf, sizeof(buf),
                     "{\"motion\":\"%s\",\"polarity\":[%d,%d],\"left_mode\":\"%s\",\"right_mode\":\"%s\"}",
                     servo.CurrentMotionName(), servo.Polarity(0), servo.Polarity(1),
                     servo.IsContinuous(0) ? "continuous" : "positional",
                     servo.IsContinuous(1) ? "continuous" : "positional");
            return std::string(buf);
        });

    ESP_LOGI("Servo", "已注册舵机 MCP 工具 (move/spin/polarity/set/action/mode/get)，镜像极性 %+d/%+d+开机停止",
             SERVO_LEFT_POLARITY, SERVO_RIGHT_POLARITY);
}
