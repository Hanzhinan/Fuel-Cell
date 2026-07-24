# NTP012 DCDC 控制算法 + 150kHz 开关级模型

## 文件说明

1. `create_ntp012_ctrl_switch_150k.m`
   - 生成 `NTP012_DCDC_Ctrl_Switch_150k.slx`
   - 从平均模型复制 `CtrlISR`
   - 从开关级 Boost 模型复制 MOS、二极管、电感、电容、负载
   - 把 `CtrlISR` 输出 duty 接到 `Variable Pulse Generator`

2. `run_ntp012_ctrl_switch_150k.m`
   - 运行模型
   - 输出 Vout、Iin、Iout、duty、state、error
   - 保存结果图 `NTP012_DCDC_Ctrl_Switch_150k_result.png`

## 当前默认设置

1. PWM 频率：150kHz
2. 功率级步长：500ns
3. 控制周期：100us
4. 默认输入：24.09V
5. 默认负载：20Ω
6. 默认目标：48V / 14A

## 使用方法

```matlab
cd('E:\NTP012_mini\matlab\dcdc_ctrl_switch_sim')
create_ntp012_ctrl_switch_150k
open_system('NTP012_DCDC_Ctrl_Switch_150k')
run_ntp012_ctrl_switch_150k
```

## 注意

1. 这个模型已经接入底层 DCDC 控制算法，所以启动会按底层软启动逻辑慢慢爬升。
2. `0.08s` 内只升到二十多伏是正常的，因为算法的目标电压软启动很慢。
3. 如果要看到接近 48V，需要把 `run_ntp012_ctrl_switch_150k.m` 里的 `caseCfg.stopTimeS` 加长，但仿真会明显变慢。
4. 高功率工况要同时看 `IIN_LAST_5MS_PEAK`，超过电感 `Isat=21.6A` 就不能当安全结果。
