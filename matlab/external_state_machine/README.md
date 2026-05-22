# NTP012 外部状态机仿真目录（预留）

本目录用于后续搭建“外部系统状态机（开机/吹扫/运行/关机/保护）”的 MATLAB/Simulink 模型。  
当前先完成 `dcdc_sim` 的升压算法验证，外部状态机建议在第二阶段接入。

建议后续文件：
1. `create_ntp012_sys_sm_model.m`：自动搭建状态机仿真骨架。
2. `NTP012_System_SM_方案_v1.md`：状态机输入输出、保护影子链对齐说明。
3. `testcases_system_sm.mlx`：按 UI 场景回放测试（开机、关机、急停、保护恢复）。

