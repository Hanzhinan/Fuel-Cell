% ntp012_init_params
% 模型初始化脚本：生成 DCDC 控制参数、硬件参数和场景时序数据。
% 该脚本由模型 InitFcn 自动调用，确保每次 sim 前变量完整。

ntp012_param = struct();

% 固件控制节拍：来自 DCDC_TEST_Driver.h / DCDC_TEST_Driver.c。
ntp012_param.Ts = 1e-4;
ntp012_param.simStopTime = 3.0;
ntp012_param.pwmFreqHz = 100000.0;
ntp012_param.isrFreqHz = 10000.0;
ntp012_param.VOLT_LOOP_DIV = 20;
ntp012_param.CURRENT_LOOP_DIV = 1;

% 固件目标与保护：与当前 DCDC_TEST_Driver.c 保持同一语义。
ntp012_param.targetVDefault = 48.0;
ntp012_param.targetVMin = 30.0;
ntp012_param.targetVMax = 54.0;
ntp012_param.iLimDefault = 8.0;
ntp012_param.iLimMin = 1.0;
ntp012_param.iLimMax = 14.0;
ntp012_param.vInMinProtect = 12.0;
ntp012_param.vOutMaxProtect = 62.0;
ntp012_param.iCritical = 20.0;
ntp012_param.dutyMin = 0.05;
ntp012_param.dutyMax = 0.75;

% PFM 轻载跳脉冲参数：与当前底层 DCDC_TEST_Driver.c 保持同一语义。
% 这里仅用于仿真复刻，不修改底层控制代码。
ntp012_param.dcmOvDeadbandV = 0.5;
ntp012_param.dcmOvTrimKp = 0.12;
ntp012_param.dcmOvTrimMax = 0.16;
ntp012_param.dcmOvSlowTrimMax = 0.0;
ntp012_param.pfmOvEnterV = 3.0;
ntp012_param.pfmOvExitV = 1.0;
ntp012_param.pfmIRefMaxA = 0.3;
ntp012_param.pfmTrimNearMaxDuty = 0.01;
ntp012_param.pfmSkipTicks = 2;
ntp012_param.ovFastDropStartV = 2.0;
ntp012_param.ovFastDropAPerS = 100.0;
ntp012_param.uvFastRiseStartV = 2.0;
ntp012_param.uvFastRiseMarginA = 0.3;
ntp012_param.uvFastRiseAPerS = 20.0;

% 固件 PID 初值：来自 DCDC_TEST_Driver.c 当前实际运行参数。
ntp012_param.kpv = 0.001;
ntp012_param.kiv = 0.005;
ntp012_param.kpi = 0.002;
ntp012_param.kii = 0.001;

% 功率板硬件参数：来自 AL5 BOM_10868295A_Y11.xls 和器件文档。
ntp012_param.L = 15e-6;             % L1: RSPQ2918-150M / PQ2918-15uH。
ntp012_param.rL = 2.6e-3;           % L1 DCR 典型值：RSPQ2918-150M 规格书 2.6mOhm。
ntp012_param.rLMax = 2.86e-3;       % L1 DCR 最大值：用于后续损耗上限工况。
ntp012_param.inductorIrms = 28.0;   % L1 温升电流：ΔT40℃ 条件。
ntp012_param.inductorIsat = 21.9;   % L1 饱和电流：电感下降 30% 条件。
ntp012_param.Cout = 1520e-6;        % 高压侧暂按 330uF*4 + 100uF*2 合计。
ntp012_param.ESR_Cout = 35e-3;      % 输出电容组 ESR 文档未给明确值，先按等效占位值，后续用实测修正。
ntp012_param.Cin = 940e-6;          % 低压侧暂按 470uF*2 合计。
ntp012_param.ESR_Cin = 40e-3;       % 输入电容组 ESR 文档未给明确值，先按等效占位值，后续用实测修正。
ntp012_param.capRipple330u63v = 1.65; % 330uF/63V 单颗纹波电流：截图资料 1.65A@100kHz。

% 功率器件参数：来自 AL5 BOM 和对应规格书，温度修正先按保守工程估计。
ntp012_param.mosPart = "SP010N07AGTH";
ntp012_param.diodeMainPart = "MBR2045DT";
ntp012_param.diodeParallelPart = "SL20100DS";
ntp012_param.mosCount = 4.0;        % BOM 中 G1~G4 共 4 颗 MOS，平均模型先按并联开关组处理。
ntp012_param.mosRdsOn25Typ = 6.7e-3; % SP010N07AGTH: Vgs=10V, Id=30A, typ 6.7mOhm。
ntp012_param.mosRdsOn25Max = 8.5e-3; % SP010N07AGTH: Vgs=10V, Id=30A, max 8.5mOhm。
ntp012_param.mosRdsOn = 12e-3;      % 工作温度下单颗等效值先按 12mOhm，后续按热实测校准。
ntp012_param.mosRdsOnEq = ntp012_param.mosRdsOn / ntp012_param.mosCount;
ntp012_param.diodeVf10A = 0.55;     % SL20100DS: IF=10A, TJ=25℃，典型正向压降。
ntp012_param.diodeVf20A = 0.65;     % SL20100DS: IF=20A, TJ=25℃，典型正向压降。
ntp012_param.diodeVf = ntp012_param.diodeVf10A;

% 控制板采样链路：来自 PS5 BOM_10868295A_Y10.xls 和当前 ADC_Driver.c。
ntp012_param.currentSenseAmp = "INA193AIDBVR";
ntp012_param.currentSenseGain = 20.0;
ntp012_param.shuntOhm = 5e-3;       % 用户现场确认采样电阻等效约 5mOhm。
ntp012_param.adcVScale = 0.03164;
ntp012_param.adcIScale = 0.008059;
ntp012_param.currentSenseOutR = 36.0;
ntp012_param.currentSenseOutC = 220e-9;
ntp012_param.currentSenseOutTau = ntp012_param.currentSenseOutR * ntp012_param.currentSenseOutC;

% 场景时序：默认按实测问题聚焦轻载/PFM，不再使用理想 Vin 硬阶跃，避免平均模型产生不真实电流尖峰。
t = (0:ntp012_param.Ts:ntp012_param.simStopTime).';
scn = zeros(numel(t), 7);
scn(:,1) = 19.6;      % vin，参考 2026-05-21 实测 SWO 中的电堆模拟输入电压。
scn(:,2) = 60.0;      % rload，先给中轻载，让输出进入恒压附近。
scn(:,3) = 54.0;      % targetV
scn(:,4) = 5.0;       % targetI，保持当前 Modbus/UI 默认 5A 输入限流
scn(:,5) = 0.0;       % startCmd
scn(:,6) = 0.0;       % softStopCmd
scn(:,7) = 0.0;       % hardStopCmd
scn(t > 0.02, 5) = 1.0;
scn(t >= 1.20, 2) = 1000.0;      % 轻载突变：用于观察 DCM/PFM 是否压住目标电压上方漂移。
scn_data = [t scn];
