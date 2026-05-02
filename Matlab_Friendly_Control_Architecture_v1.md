# Embedded Matlab-Friendly 控制架构 (v1)

## 1. 目标和范围

本方案用于 `NTP012_Embedded` 控制层重构，目标是:

- 控制逻辑改成固定周期 `step()`
- 后续可平滑切换到 Matlab/Simulink/Stateflow 产码
- 不改变底层驱动分层 (`ADC/GPIO/PWM/UART/CAN/Flash`)

当前对齐代码基线:

- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Inc\sys_ctrl.h`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_ctrl.c`
- `E:\NTP012_mini\code\NTP012_ALL\NTP012_Embedded\Core\Src\sys_prot.c`

## 2. 架构分层

```mermaid
flowchart TB
    A["Drivers / HAL\nADC GPIO PWM UART(485) CAN Flash"] --> B["I/O Adapter\n采样归一化 + 命令解码 + 参数装载"]
    B --> C["Control Core (step)\nStateflow/Simulink or hand C"]
    C --> D["Actuator Mapper\n阀门/风扇/DCDC 输出映射"]
    C --> E["Status & Fault Mapper\n内部状态 -> 对外协议码"]
    D --> A
    E --> F["Host/485/CAN 上报"]
```

边界原则:

- `Control Core` 只做“输入 -> 计算 -> 输出”，不直接访问 `HAL_*`。
- 驱动层不做策略判断，只执行命令。
- 对外协议码与内部控制状态解耦，不再共用一个枚举值。

## 3. 固定周期调度

建议统一基准节拍 `10ms`，在其上派生慢速任务:

| 任务 | 周期 | 责任 |
|---|---:|---|
| `Control_StepFast_10ms` | 10ms | 状态机、保护判定去抖计数、关键联锁、阀门与 DCDC 使能裁决 |
| `Control_StepMid_100ms` | 100ms | 供氢吹扫时序、运行目标更新、报警恢复逻辑 |
| `Control_StepSlow_1s` | 1000ms | 风扇温控外环、能量累计、统计与维护计数 |

主循环建议形态:

```c
void App_Loop(void)
{
    if (tick_10ms) {
        IO_ReadAndNormalize(&in);
        Control_StepFast_10ms(&ctx, &in, &out);
        IO_ApplyFast(&out);
    }

    if (tick_100ms) {
        Control_StepMid_100ms(&ctx, &in, &out);
        IO_ApplyMid(&out);
    }

    if (tick_1s) {
        Control_StepSlow_1s(&ctx, &in, &out);
        IO_ApplySlow(&out);
        Proto_Publish(&ctx, &in, &out);
    }
}
```

## 4. 输入/输出结构体 (先定稿)

建议先在 C 中固化以下接口，后续 Matlab 侧按同名 bus 映射。

```c
typedef struct
{
    /* 命令输入 */
    uint8_t cmd_start;
    uint8_t cmd_stop;
    uint8_t cmd_reset;
    uint8_t cmd_test_mode;

    /* 电堆与DCDC测量 */
    float pile_v_in;          /* V */
    float pile_i_in;          /* A */
    float dc_v_out;           /* V */
    float dc_i_out;           /* A */
    int16_t pile_temp_c;      /* C */
    int16_t dc_temp_c;        /* C */
    int16_t env_temp_c;       /* C */

    /* 气路测量 */
    float h2_in_kpa;          /* 进氢压力 */
    float h2_bottle_kpa;      /* 瓶压 */
    uint8_t h2_leak_pct;      /* 氢浓度/泄漏指标 */

    /* 电池/BMS/系统 */
    uint8_t bms_ready;
    uint8_t estop_active;
    uint8_t hw_fault_latched;

    /* 时间基准 */
    uint32_t tick_ms;
} ControlInput_t;

typedef struct
{
    /* 执行器命令 */
    uint8_t h2_inlet_valve_on;
    uint8_t purge_valve_on;
    uint8_t dcdc_enable;
    float dcdc_target_v;      /* V */
    float dcdc_target_i;      /* A */
    uint8_t fan_pwm_pct;      /* 0..100 */

    /* 状态输出 */
    uint8_t ctrl_state;       /* 内部状态枚举 */
    uint8_t ctrl_substate;    /* 子状态 */
    uint8_t alarm_active;
    uint8_t fault_active;
    uint16_t fault_code;
    uint16_t warn_code;

    /* 调试可观测量 */
    uint16_t purge_countdown_100ms;
    int16_t temp_err_c;
} ControlOutput_t;

typedef struct
{
    /* 去抖与计时器 */
    uint16_t start_ok_cnt_10ms;
    uint16_t shutdown_cool_cnt_100ms;
    uint16_t alarm_recover_cnt_100ms;

    /* PID状态 */
    float fan_pid_i;
    float fan_pid_prev_err;

    /* 当前控制态 */
    uint8_t state;
    uint8_t substate;
    uint8_t latched_fault;
} ControlContext_t;
```

## 5. 状态机边界 (先定稿)

内部控制状态建议:

```c
typedef enum
{
    CTRL_ST_SELF_TEST = 0,
    CTRL_ST_STANDBY,
    CTRL_ST_STARTUP,
    CTRL_ST_RUN,
    CTRL_ST_ALARM_DERATE,
    CTRL_ST_SHUTDOWN,
    CTRL_ST_FAULT_LATCH
} CtrlState_e;
```

边界约束:

- 状态机负责:
  - 仅决定状态迁移
  - 仅决定“允许哪些动作”
  - 产生目标命令 (`dcdc_enable/target/fan/valve`)
- 动作执行层负责:
  - 将目标命令写入驱动
  - 执行硬件顺序保护 (如开阀后延时再使能)
- 保护层负责:
  - 统一输出 `warn/fault + severity`
  - 不直接改 GPIO，不直接跳系统状态
- 协议层负责:
  - `CtrlState_e` 映射到当前对外 `SYSTEM_*` 编码
  - 避免协议码反向驱动控制决策

## 6. 关键迁移映射 (现网到新架构)

| 现有位置 | 新归属 |
|---|---|
| `System_StatusSW()` 大 `switch` | `Control_StepFast_10ms()` 状态机 |
| `temp_control()` | `Control_StepSlow_1s()` 风扇控制 |
| `gpio_control_process()` | `Control_StepMid_100ms()` 吹扫调度 |
| `Pile_Protect()/DCDC_Protect()` | `Protection_Eval_10ms()`，输出事件 |
| `BugNumber + SYSTEM_*` 混合判定 | `fault/warn event` + `state machine` 解耦 |

## 7. Matlab 对接接口约定

- Matlab 模型输入 bus 对应 `ControlInput_t`
- Matlab 模型输出 bus 对应 `ControlOutput_t`
- `ControlContext_t` 对应 `DWork/UnitDelay` 内部状态
- 代码生成建议:
  - 关闭动态内存
  - 使用固定步长离散求解
  - 目标文件保留纯函数 `*_step()` 风格

## 8. 首轮实施顺序

1. 在 `NTP012_Embedded` 新建 `control_core/`，先放手写 C 的 `step` 框架。
2. 用适配层把现有采样变量灌入 `ControlInput_t`。
3. 先迁移状态机和保护事件，保持行为等价。
4. 再迁移风扇和供氢策略。
5. 最后替换为 Matlab 产码内核，外部接口不变。
