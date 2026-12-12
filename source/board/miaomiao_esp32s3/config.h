// =============================================================================
//  miaomiao-esp32s3 / config.h
//  由固件二进制逆向还原（非原厂源码，原厂未公开）
//  依据：app_ota0.bin 中的符号名、日志字符串、外设 API 调用序列
//  版本：xiaozhi v2.2.2 / IDF v5.5.4 / 编译于 2026-07-18 15:19:34
//
//  ⚠️ 标记 [待确认] 的宏必须实测填写，否则屏幕/摄像头/舵机不会工作。
//     标记 [已确认] 的宏来自二进制，可直接使用。
// =============================================================================
#ifndef _BOARD_CONFIG_H_
#define _BOARD_CONFIG_H_

#include <driver/gpio.h>
#include <esp_codec_dev_defaults.h>   // ES8311_CODEC_DEFAULT_ADDR（本头文件需自包含）

// -----------------------------------------------------------------------------
// 音频：ES8311 I2S 编解码器
// [已确认] 启动日志 Es8311AudioCodec: Duplex channels created / Slave mode
// [已确认] I2S0 引脚经 GPIO 矩阵实测（2026-11-16 JTAG）：
//          MCLK=GPIO3, BCLK=GPIO38, LRCK/WS=GPIO21,
//          DOUT(ESP→codec DSDIN, 喇叭)=GPIO45, DIN(codec ASDOUT→ESP, 麦克风)=GPIO46
// [已确认] codec 控制口 = I2C0：SDA=GPIO1, SCL=GPIO2
// -----------------------------------------------------------------------------
#define AUDIO_INPUT_SAMPLE_RATE  24000
#define AUDIO_OUTPUT_SAMPLE_RATE 24000

#define AUDIO_CODEC_ES8311_ENCODE

#define AUDIO_I2S_GPIO_MCLK     GPIO_NUM_3    // [已确认]
#define AUDIO_I2S_MIC_GPIO_WS   GPIO_NUM_21   // [已确认] 与输出共用 LRCK
#define AUDIO_I2S_MIC_GPIO_SCK  GPIO_NUM_38   // [已确认] 与输出共用 BCLK
#define AUDIO_I2S_MIC_GPIO_DIN  GPIO_NUM_46   // [已确认] codec ASDOUT
#define AUDIO_I2S_SPK_GPIO_DOUT GPIO_NUM_45   // [已确认] ESP DOUT → codec DSDIN
#define AUDIO_I2S_SPK_GPIO_BCLK GPIO_NUM_38   // [已确认]
#define AUDIO_I2S_SPK_GPIO_LRCK GPIO_NUM_21   // [已确认]

// ES8311 控制口 I2C（[已确认] 二进制含 i2c_new_master_bus + InitializeCodecI2c）
#define AUDIO_CODEC_I2C_SDA_PIN GPIO_NUM_1    // [已确认]
#define AUDIO_CODEC_I2C_SCL_PIN GPIO_NUM_2    // [已确认]
#define AUDIO_CODEC_ES8311_ADDR ES8311_CODEC_DEFAULT_ADDR

// 功放使能：全部 GPIO 输出资源中未发现独立 PA 脚（仅 GPIO0 一个空闲 GPIO 输出，
// 分配给屏幕 DC），判断功放常开或由 codec 直驱 —— 实测无声再排查
#define AUDIO_PA_ENABLE_PIN     GPIO_NUM_NC   // [待确认] 可能硬件直通

// -----------------------------------------------------------------------------
// 显示：GC9A01 圆屏 ×2（[已确认] esp_lcd_new_panel_gc9a01 / SPI3_HOST /
//       invert_color=true / mirror(true,false)）
// 分辨率 240×240 —— [已确认] 来自 assets 包 index.json 的 display_config
// 与 emoji GIF 的逻辑屏幕尺寸（1.28" 圆屏标准规格）
// 8-pin 排线 = GND VCC SCL SDA RES DC CS BLK
// -----------------------------------------------------------------------------
#define DISPLAY_WIDTH   240
#define DISPLAY_HEIGHT  240

#define DISPLAY_SPI_HOST        SPI3_HOST     // [已确认]
#define DISPLAY_SCLK_PIN        GPIO_NUM_41   // [已确认] GPIO 矩阵实测 SPI3 CLK
#define DISPLAY_MOSI_PIN        GPIO_NUM_42   // [已确认] GPIO 矩阵实测 SPI3 MOSI
#define DISPLAY_MISO_PIN        GPIO_NUM_NC   // 一般不用，置 NC

// 两屏并联驱动（同总线同 CS 同 DC，同时写入相同内容——表情双眼同步显示）
// 2026-11-18 objdump 反汇编 vendor 固件铁证：DC=GPIO48, RST=GPIO0（vendor 经
// esp_lcd_panel_reset 驱动）。GPIO34-48 走 IOMUX 不经 GPIO 矩阵，JTAG 矩阵扫描看不到
#define DISPLAY_LEFT_CS_PIN     GPIO_NUM_47   // [已确认] GPIO 矩阵实测 SPI3 CS0
#define DISPLAY_LEFT_DC_PIN     GPIO_NUM_48   // [已确认] vendor io_config.dc_gpio_num=48
#define DISPLAY_LEFT_RST_PIN    GPIO_NUM_0    // [已确认] vendor panel_config.reset_gpio_num=0
#define DISPLAY_LEFT_BL_PIN     GPIO_NUM_NC   // [已确认] vendor GetBacklight() 为空，硬件常亮

// 右眼与左眼完全并联
#define DISPLAY_RIGHT_CS_PIN    GPIO_NUM_47   // [已确认] 共用 CS
#define DISPLAY_RIGHT_DC_PIN    GPIO_NUM_48   // [已确认] 共用 DC=48
#define DISPLAY_RIGHT_RST_PIN   GPIO_NUM_0    // [已确认] 共用 RST=GPIO0
#define DISPLAY_RIGHT_BL_PIN    GPIO_NUM_NC   // [已确认] 硬件常亮

// 背光：未发现控制脚，疑似硬件常亮
#define DISPLAY_BACKLIGHT_PIN   GPIO_NUM_NC   // [待确认]
#define DISPLAY_BACKLIGHT_OUTPUT_INVERT false

// 像素时钟
#define DISPLAY_PIXEL_CLOCK_HZ  (40 * 1000 * 1000)
// LVGL 层旋转参数（vendor 反汇编实锤 2026-11-18：SpiLcdDisplay 构造传入 mirror_x=true）
// 面板层 esp_lcd_panel_mirror(true,false) + LVGL 层 mirror_x=true 双重翻转 = 正常方向
#define DISPLAY_MIRROR_X true
#define DISPLAY_MIRROR_Y false
#define DISPLAY_SWAP_XY  false

// -----------------------------------------------------------------------------
// 摄像头：DVP + OV3660
// [已确认] 2026-11-16 JTAG GPIO 矩阵实测完整 DVP 路由：
//   XCLK=GPIO15(输出), SCCB=I2C1(SDA=GPIO4, SCL=GPIO5),
//   D0-D7={11,9,8,10,12,18,17,16}, PCLK=GPIO13, HREF=GPIO7, VSYNC=GPIO6
// [待确认] PWDN/RESET：未发现控制脚，疑似硬件直通
// -----------------------------------------------------------------------------
#define CAMERA_PIN_PWDN    GPIO_NUM_NC        // [待确认] 疑似硬件直通
#define CAMERA_PIN_RESET   GPIO_NUM_NC        // [待确认] 疑似硬件直通
#define CAMERA_PIN_XCLK    GPIO_NUM_15        // [已确认]
#define CAMERA_PIN_SIOD    GPIO_NUM_4         // [已确认] I2C1 SDA
#define CAMERA_PIN_SIOC    GPIO_NUM_5         // [已确认] I2C1 SCL

#define CAMERA_PIN_D7      GPIO_NUM_16        // [已确认]
#define CAMERA_PIN_D6      GPIO_NUM_17        // [已确认]
#define CAMERA_PIN_D5      GPIO_NUM_18        // [已确认]
#define CAMERA_PIN_D4      GPIO_NUM_12        // [已确认]
#define CAMERA_PIN_D3      GPIO_NUM_10        // [已确认]
#define CAMERA_PIN_D2      GPIO_NUM_8         // [已确认]
#define CAMERA_PIN_D1      GPIO_NUM_9         // [已确认]
#define CAMERA_PIN_D0      GPIO_NUM_11        // [已确认]
#define CAMERA_PIN_VSYNC   GPIO_NUM_6         // [已确认]
#define CAMERA_PIN_HREF    GPIO_NUM_7         // [已确认]
#define CAMERA_PIN_PCLK    GPIO_NUM_13        // [已确认]

#define CAMERA_XCLK_FREQ_HZ 20000000

// -----------------------------------------------------------------------------
// 舵机：SG90 ×2，LEDC 低速模式，共用 TIMER0
// [已确认] 启动日志 "SG90: 舵机初始化成功 - GPIO:39, 通道:0, 定时器:0" / "GPIO:40, 通道:1"
// [已确认] 2026-11-16 JTAG 读回 vendor 定时器实配：APB 80MHz / CLK_DIV=50000(195.3125) /
//          13bit = 精确 50.00Hz；CH0/CH1 SIG_OUT_EN 常开，DUTY 持续输出
// [已验证] 2026-11-16 JTAG 在线改写 DUTY 成功驱动舵机扫掠（写后 vendor 任务脱力归零，
//          证明写入真实生效）
// [已确认] CN7 / CN8 为三线舵机口（橙=信号 红=V+ 棕=GND），5V 独立升压供电
// -----------------------------------------------------------------------------
#define SERVO_COUNT            2

#define SERVO_LEFT_GPIO        GPIO_NUM_39    // [已确认] CN7 信号线（LEDC 通道0）
#define SERVO_RIGHT_GPIO       GPIO_NUM_40    // [已确认] CN8 信号线（LEDC 通道1）

#define SERVO_LEDC_SPEED_MODE  LEDC_LOW_SPEED_MODE
#define SERVO_LEDC_TIMER       LEDC_TIMER_0   // [已确认] 固件日志 + 通道寄存器 TIMER_SEL=0
#define SERVO_LEDC_FREQ_HZ     50             // [已确认] 80e6/(50000/256*8192)=50.00Hz
#define SERVO_LEDC_RESOLUTION  LEDC_TIMER_13_BIT  // [已确认] DUTY_RES=13

// 脉宽标定：SG90 数据手册 500–2500us 对应 0–180°
// 实机如出现两端抖动或撞限位，用 servo_calibrate 微调这两个值
#define SERVO_MIN_PULSE_US     500
#define SERVO_MAX_PULSE_US     2500
#define SERVO_MIN_ANGLE        0
#define SERVO_MAX_ANGLE        180
#define SERVO_CENTER_ANGLE     90

// -----------------------------------------------------------------------------
// [2026-12-11 定版] 本机装的是 S90 无角度限制（360° 连续旋转）电机 ×2，
// 因此**默认就是连续旋转模式**，绝不能再用 0-180° 角度语义驱动。
//   1500us = 停止（不动）
//   >1500us = 顺时针 CW（SERVO_CONT_CW_SIGN=+1 时）
//   <1500us = 逆时针 CCW
//   偏离 1500us 越多转得越快
// 若实测顺/逆时针与预期相反，只需把 SERVO_CONT_CW_SIGN 改成 -1，无需改方向表。
// -----------------------------------------------------------------------------
#define SERVO_CONT_STOP_PULSE_US   1500   // 停止/零速脉宽（开机默认输出，确保重启不乱转）
#define SERVO_CONT_SPEED_SPAN_US   500    // 全速偏移量（500us≈全速）
#define SERVO_CONT_CW_SIGN          +1     // [2026-12-12 用户实测定版] 高脉宽(1800)=逆时针=前进方向
// 用户实测最终规则（2026-12-18 口述，直接固化）：
// [2026-12-12 18:45 用户重新实测·按字面照刷] 观察角度=从车顶往下看：
//   前进 = 左逆时针 + 右顺时针  → 1800/1200
//   后退 = 左顺时针 + 右逆时针  → 1200/1800
//   左转 = 左顺时针 + 右顺时针  → 1200/1200
//   右转 = 左逆时针 + 右逆时针  → 1800/1800
// （逆=高脉宽1800，顺=低脉宽1200；左右各自独立按字面翻译）
                                           // 两个 SG90 镜像安装（图中标签一正一倒），CW_SIGN 整体翻转后前进/后退/左右转一起校正
#define SERVO_DEFAULT_CONTINUOUS   true   // 开机默认连续旋转模式（S90 无限位）

// [2026-12-11 关键修正] 两个电机是**镜像安装**的：
//   同样脉宽送进左右电机，从各自轮子外侧看，转向是相反的。
//   因此要让车直行（两轮都向前滚），左右必须收到**相同的脉宽**；
//   若发相反脉宽，两轮一前一后 → 原地转圈（上一版实测现象）。
// 下面两个"极性系数"把【视觉转向】翻译成【脉宽方向】：
//   脉宽方向 = 视觉方向 × 极性系数 × SERVO_CONT_CW_SIGN
// 左=+1 右=-1 时，前进(左顺+1 右逆-1) → 脉宽方向都=+1 → 左右同脉宽 → 直行。
#define SERVO_LEFT_POLARITY         +1
#define SERVO_RIGHT_POLARITY        -1

// 四方向运动表：[左电机, 右电机]，+1=顺时针 -1=逆时针 0=不动
//   前进：左顺时针 右逆时针      后退：左逆时针 右顺时针
//   右转：左顺时针 右不动        左转：左不动 右逆时针
#define SERVO_MOTION_FORWARD_L   +1
#define SERVO_MOTION_FORWARD_R   +1
#define SERVO_MOTION_BACKWARD_L  -1
#define SERVO_MOTION_BACKWARD_R  -1
#define SERVO_MOTION_RIGHT_L     +1
#define SERVO_MOTION_RIGHT_R     -1
#define SERVO_MOTION_LEFT_L      -1
#define SERVO_MOTION_LEFT_R      +1

// -----------------------------------------------------------------------------
// 按键与电池
// [已确认] 2026-11-16 固件字符串 "Exit MAC address screen by button 43/44"
//          + GPIO_IN1 实测 GPIO43/44 空闲均为高（上拉）→ 双按键 GPIO43/44
// [2026-11-19 修正] 原厂 BatterygetVoltage() 固件二进制铁证：
//          adc_oneshot_config_channel(adc_handle, ADC_CHANNEL_3, ...) + adc_cali_raw_to_voltage
//          → ADC1_CH3（GPIO4，与摄像头 SCCB SDA 复用 pad，原厂分时复用设计）。
//          此前推断 ADC2_CH3=GPIO14 错误：ADC2 与 WiFi 互斥，读取恒失败 → 电量恒 0%。
// -----------------------------------------------------------------------------
#define BOOT_BUTTON_GPIO        GPIO_NUM_43   // [已确认] 按键1（长按显示 MAC）
#define SECOND_BUTTON_GPIO      GPIO_NUM_44   // [已确认] 按键2

#define BATTERY_ADC_CHANNEL     ADC_CHANNEL_3 // [已确认] 原厂通道 3
#define BATTERY_ADC_GPIO        GPIO_NUM_14   // [实测确认] 1324mV 稳定读数（ADC2_CH3）
#define BATTERY_ADC_UNIT        ADC_UNIT_2    // [实测确认] WiFi 环境下读取 ESP_OK，无互斥问题
#define BATTERY_ADC_ATTEN       ADC_ATTEN_DB_12
// 分压比：实测 1324mV（充电中）→ ×3.0 ≈ 3.97V ≈ 满电附近，推断 1/3 分压
#define BATTERY_VOLTAGE_RATIO   3.0f          // [推断 1/3 分压] 档位显示容错大，偏差一格可再校
#define BATTERY_FULL_MV         4000  // [实测校准] 浮充 3.97V≈满格；锂电 3.6-4.0V 集中 80% 电量区间
#define BATTERY_EMPTY_MV        3300
#define BATTERY_CRITICAL_PERCENT 5            // [已确认] 低于此值进 deep sleep

#endif // _BOARD_CONFIG_H_
