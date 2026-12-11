// =============================================================================
//  servo_controller.h  —  SG90 舵机控制器（角度 + 时长双参数，带缓动与队列）
//
//  设计要点：
//  1) LEDC 50Hz / 13bit 输出标准舵机 PWM，脉宽范围可在 config.h 标定
//  2) MoveTo(angle, duration_ms) 用 esp_timer 每 20ms 递进一格占空比，
//     duration_ms 越大转得越慢 —— 这就是"慢慢转"的物理实现
//  3) 每舵机独立 ramp 槽 + 独立队列：两个舵机可同时动作（各按各的时序），
//     仅初始化上电时错峰 50ms 防电流冲击；同通道动作保持 FIFO 顺序
//  4) 对外只暴露语义化接口，MCP 层只做参数搬运
// =============================================================================
#pragma once

#include <atomic>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

#include <driver/ledc.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "config.h"

class ServoController {
public:
    struct Channel {
        gpio_num_t gpio;
        ledc_channel_t ledc_channel;
        int current_angle;    // 当前角度（度）
        int target_angle;     // 目标角度
        int pulse_us;         // 当前脉宽
        bool continuous = SERVO_DEFAULT_CONTINUOUS;  // S90 无限位，开机默认连续旋转
    };

    static ServoController& GetInstance() {
        static ServoController instance;
        return instance;
    }

    // 初始化 LEDC 定时器与通道；失败返回 false 并打印原因
    bool Initialize();

    // 立即到位（duration_ms = 0 时等价于直接设占空比）
    // index: 0=左舵机 1=右舵机；-1 表示两个一起
    // 返回 false 表示未初始化或参数越界
    bool MoveTo(int index, int angle, int duration_ms);

    // 读当前角度；-1 表示读全部，返回 vector 长度 SERVO_COUNT
    int GetAngle(int index) const;

    // 预设动作（与固件里"生气的摸了你的耳朵"等情绪动作对应）
    bool RunAction(const std::string& name, int speed_percent);

    // ---- 连续转动模式（改装舵机） ----
    // 切换单个舵机的定位/连续模式；切回定位模式时自动回中
    bool SetContinuous(int index, bool enable);
    bool IsContinuous(int index) const { return (index >= 0 && index < SERVO_COUNT) && channels_[index].continuous; }

    // 单电机旋转：direction +1=顺时针 -1=逆时针 0=立即停止
    // speed_percent 0-100（0 亦即停止）；duration_ms 后自动停止（=0 则一直转）
    bool Drive(int index, int direction, int speed_percent, int duration_ms);

    // ---- 四方向运动（S90 无限位连续旋转舵机的主接口）----
    enum class Motion { kStop, kForward, kBackward, kLeft, kRight };
    // 按 config.h 的运动表同时驱动左右电机；速度 0-100，duration_ms=0 表示一直走
    bool Move(Motion motion, int speed_percent, int duration_ms);
    bool Stop() { return Move(Motion::kStop, 0, 0); }
    const char* CurrentMotionName() const;

    // 镜像安装极性：把"视觉转向"翻译成"脉宽方向"。
    // 若实测整体方向反了（顺/逆时针定义相反），可运行时整体翻转极性，无需重编译。
    bool FlipPolarity();
    int Polarity(int index) const;

    bool IsReady() const { return ready_; }

private:
    ServoController() = default;

    struct Step {
        int index;
        int angle;
        int duration_ms;
    };

    void Enqueue(Step step);
    static void TimerCallback(void* arg);
    static void WorkerTask(void* arg);
    void ApplyPulse(Channel& ch, int pulse_us);
    static int AngleToPulse(int angle);

    Channel channels_[SERVO_COUNT] = {
        {SERVO_LEFT_GPIO,  LEDC_CHANNEL_0, SERVO_CENTER_ANGLE, SERVO_CENTER_ANGLE, SERVO_MIN_PULSE_US},
        {SERVO_RIGHT_GPIO, LEDC_CHANNEL_1, SERVO_CENTER_ANGLE, SERVO_CENTER_ANGLE, SERVO_MIN_PULSE_US},
    };

    bool ready_ = false;
    Motion motion_ = Motion::kStop;   // 当前运动状态（供日志/状态查询）
    int polarity_[SERVO_COUNT] = {SERVO_LEFT_POLARITY, SERVO_RIGHT_POLARITY};
    std::deque<Step> queues_[SERVO_COUNT];   // 每舵机独立队列
    std::mutex mutex_;
    TaskHandle_t worker_ = nullptr;
    esp_timer_handle_t timer_ = nullptr;     // 单一定时器轮询所有活动 ramp

    // 插值运行时状态（每舵机独立，允许同时动作）
    struct Ramp {
        std::atomic<bool> active{false};
        int index = -1;
        int from_pulse = 0;
        int to_pulse = 0;
        int total_steps = 0;
        int step_index = 0;
    };
    Ramp ramps_[SERVO_COUNT];

    // 连续转动模式的自动停止定时器（每通道一个）
    esp_timer_handle_t cont_timer_[SERVO_COUNT] = {nullptr, nullptr};
    static void ContStopCallback(void* arg);   // arg = &channels_[i]
};
