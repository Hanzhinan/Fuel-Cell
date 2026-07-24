% create_ntp012_ctrl_switch_150k
% 生成“DCDC 控制算法 + 150kHz 开关级 Boost 功率级”的联调模型。
%
% 模型来源：
% 1. 控制算法来自 dcdc_sim/NTP012_DCDC_Avg_Run_v1.slx 的 CtrlISR 模块。
% 2. 功率级来自 E:/NTP012/boost/boost_150k_ntp012.slx。
%
% 生成结果：
% E:/NTP012_mini/matlab/dcdc_ctrl_switch_sim/NTP012_DCDC_Ctrl_Switch_150k.slx
%
% 注意：
% 该脚本不修改底层 C 文件，也不覆盖原始 boost.slx。

clearvars;
bdclose('all');

scriptDir = fileparts(mfilename('fullpath'));
targetModelName = 'NTP012_DCDC_Ctrl_Switch_150k';
targetModelPath = fullfile(scriptDir, [targetModelName '.slx']);

avgModelDir = fullfile('E:', 'NTP012_mini', 'matlab', 'dcdc_sim');
avgModelName = 'NTP012_DCDC_Avg_Run_v1';
avgModelPath = fullfile(avgModelDir, [avgModelName '.slx']);

switchModelPath = fullfile('E:', 'NTP012', 'boost', 'boost_150k_ntp012.slx');
if ~isfile(switchModelPath)
    error('找不到开关级功率模型：%s，请先运行 E:/NTP012/boost/setup_boost_150k_ntp012.m', switchModelPath);
end
if ~isfile(avgModelPath)
    error('找不到平均算法模型：%s', avgModelPath);
end

if bdIsLoaded(targetModelName)
    close_system(targetModelName, 0);
end

copyfile(switchModelPath, targetModelPath, 'f');
load_system(targetModelPath);
load_system(avgModelPath);

cfg.vinV = 24.09;
cfg.rloadOhm = 20.0;
cfg.targetV = 48.0;
cfg.targetCurrentA = 14.0;
cfg.pwmFreqHz = 150000.0;
cfg.powerStepS = 5e-7;
cfg.ctrlStepS = 1e-4;
cfg.stopTimeS = 0.08;

% 功率级使用 500ns 离散步长。150kHz 每周期约 6.67us，因此每周期约 13 个仿真点。
set_param(targetModelName, 'StopTime', num2str(cfg.stopTimeS, '%.12g'));
set_param([targetModelName '/powergui'], ...
          'SimulationMode', 'Discrete', ...
          'SampleTime', num2str(cfg.powerStepS, '%.12g'));
set_param([targetModelName '/Variable Pulse Generator'], ...
          'SampleTime', num2str(cfg.powerStepS, '%.12g'));
set_param([targetModelName '/Constant'], ...
          'Value', ['1/' num2str(cfg.pwmFreqHz, '%.12g')]);

% 默认工况先用轻一些的负载验证闭环链路。实际高功率工况在运行脚本里改。
set_param([targetModelName '/DC Voltage Source'], ...
          'Amplitude', num2str(cfg.vinV, '%.12g'));
set_param([targetModelName '/Parallel RLC Branch2'], ...
          'Resistance', num2str(cfg.rloadOhm, '%.12g'));
set_param([targetModelName '/Parallel RLC Branch1'], ...
          'InitialVoltage', num2str(cfg.vinV, '%.12g'));
set_param([targetModelName '/Series RLC Branch'], ...
          'SetiL0', 'off', ...
          'InitialCurrent', '0');

% 删除开环 duty 到 PWM 的连线，改由 CtrlISR 输出 duty 驱动 MOS。
% 该 Variable Pulse Generator 的第 1 输入为 duty，第 2 输入为 period。
delete_input_line([targetModelName '/Variable Pulse Generator'], 1);

% 复制当前平均模型里的 DCDC 控制核心。
add_block([avgModelName '/CtrlISR'], [targetModelName '/CtrlISR'], ...
          'Position', [760 330 930 430]);

% 控制输入：u = [vin,vout,iin,iout,targetV,targetI,start,soft,hard]。
add_block('simulink/Signal Routing/Mux', [targetModelName '/Ctrl_Input_Mux'], ...
          'Inputs', '9', ...
          'Position', [680 330 705 520]);

add_zoh(targetModelName, 'ZOH_Vin', [500 330 560 360], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_Vout', [500 370 560 400], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_Iin', [500 410 560 440], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_Iout', [500 450 560 480], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_TargetV', [500 490 560 520], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_TargetI', [500 530 560 560], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_Start', [500 570 560 600], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_SoftStop', [500 610 560 640], cfg.ctrlStepS);
add_zoh(targetModelName, 'ZOH_HardStop', [500 650 560 680], cfg.ctrlStepS);

add_block('simulink/Sources/Constant', [targetModelName '/Ctrl_VinConst'], ...
          'Value', num2str(cfg.vinV, '%.12g'), ...
          'Position', [350 330 430 360]);
add_block('simulink/Sources/Constant', [targetModelName '/Ctrl_TargetVConst'], ...
          'Value', num2str(cfg.targetV, '%.12g'), ...
          'Position', [350 490 430 520]);
add_block('simulink/Sources/Constant', [targetModelName '/Ctrl_TargetIConst'], ...
          'Value', num2str(cfg.targetCurrentA, '%.12g'), ...
          'Position', [350 530 430 560]);
add_block('simulink/Sources/Step', [targetModelName '/Ctrl_StartStep'], ...
          'Time', '0.002', ...
          'Before', '0', ...
          'After', '1', ...
          'SampleTime', num2str(cfg.ctrlStepS, '%.12g'), ...
          'Position', [350 570 430 600]);
add_block('simulink/Sources/Constant', [targetModelName '/Ctrl_SoftStopConst'], ...
          'Value', '0', ...
          'Position', [350 610 430 640]);
add_block('simulink/Sources/Constant', [targetModelName '/Ctrl_HardStopConst'], ...
          'Value', '0', ...
          'Position', [350 650 430 680]);

add_line(targetModelName, 'Ctrl_VinConst/1', 'ZOH_Vin/1', 'autorouting', 'on');
add_line(targetModelName, 'Voltage Measurement/1', 'ZOH_Vout/1', 'autorouting', 'on');
add_line(targetModelName, 'Current Measurement/1', 'ZOH_Iin/1', 'autorouting', 'on');
add_line(targetModelName, 'Current Measurement1/1', 'ZOH_Iout/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_TargetVConst/1', 'ZOH_TargetV/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_TargetIConst/1', 'ZOH_TargetI/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_StartStep/1', 'ZOH_Start/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_SoftStopConst/1', 'ZOH_SoftStop/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_HardStopConst/1', 'ZOH_HardStop/1', 'autorouting', 'on');

zohNames = {'ZOH_Vin','ZOH_Vout','ZOH_Iin','ZOH_Iout','ZOH_TargetV', ...
            'ZOH_TargetI','ZOH_Start','ZOH_SoftStop','ZOH_HardStop'};
for idx = 1:numel(zohNames)
    add_line(targetModelName, [zohNames{idx} '/1'], ['Ctrl_Input_Mux/' num2str(idx)], 'autorouting', 'on');
end
add_line(targetModelName, 'Ctrl_Input_Mux/1', 'CtrlISR/1', 'autorouting', 'on');

% 控制输出：y = [duty,state,error,isDcm,iRef,pfmActive,iinCtrl,pfmHardActive]。
add_block('simulink/Signal Routing/Demux', [targetModelName '/Ctrl_Output_Demux'], ...
          'Outputs', '8', ...
          'Position', [980 330 1005 520]);
add_line(targetModelName, 'CtrlISR/1', 'Ctrl_Output_Demux/1', 'autorouting', 'on');
add_line(targetModelName, 'Ctrl_Output_Demux/1', 'Variable Pulse Generator/1', 'autorouting', 'on');

add_log(targetModelName, 'ctrlswitch_duty', 'Ctrl_Output_Demux/1', [1080 330 1220 360]);
add_log(targetModelName, 'ctrlswitch_state', 'Ctrl_Output_Demux/2', [1080 370 1220 400]);
add_log(targetModelName, 'ctrlswitch_error', 'Ctrl_Output_Demux/3', [1080 410 1220 440]);
add_log(targetModelName, 'ctrlswitch_is_dcm', 'Ctrl_Output_Demux/4', [1080 450 1220 480]);
add_log(targetModelName, 'ctrlswitch_iref', 'Ctrl_Output_Demux/5', [1080 490 1220 520]);
add_log(targetModelName, 'ctrlswitch_pfm', 'Ctrl_Output_Demux/6', [1080 530 1220 560]);
add_log(targetModelName, 'ctrlswitch_iin_ctrl', 'Ctrl_Output_Demux/7', [1080 570 1220 600]);
add_log(targetModelName, 'ctrlswitch_pfm_hard', 'Ctrl_Output_Demux/8', [1080 610 1220 640]);

% 物理输出单独用清晰变量名保存，避免和原 boost150_* 输出混淆。
add_log(targetModelName, 'ctrlswitch_vout', 'Voltage Measurement/1', [1080 80 1220 110]);
add_log(targetModelName, 'ctrlswitch_iin', 'Current Measurement/1', [1080 120 1220 150]);
add_log(targetModelName, 'ctrlswitch_iout', 'Current Measurement1/1', [1080 160 1220 190]);

annotationText = sprintf(['Ctrl + 150kHz switch model\\n', ...
                          'Power step = %.1f ns, Ctrl step = %.1f us\\n', ...
                          'Default: Vin=%.2fV, Rload=%.1fΩ, Target=%.1fV, Ilim=%.1fA'], ...
                         cfg.powerStepS * 1e9, cfg.ctrlStepS * 1e6, ...
                         cfg.vinV, cfg.rloadOhm, cfg.targetV, cfg.targetCurrentA);
modelNote = Simulink.Annotation(targetModelName, annotationText);
modelNote.Position = [340 720 760 800];

save_system(targetModelName, targetModelPath);
close_system(avgModelName, 0);
close_system(targetModelName, 0);

fprintf('已生成模型：%s\n', targetModelPath);
fprintf('默认参数：Vin=%.2fV, Rload=%.1fΩ, TargetV=%.1fV, TargetI=%.1fA, PWM=150kHz, power step=%.0fns\n', ...
        cfg.vinV, cfg.rloadOhm, cfg.targetV, cfg.targetCurrentA, cfg.powerStepS * 1e9);

function add_zoh(modelName, blockName, position, sampleTimeS)
% 添加控制周期采样保持块，保证 CtrlISR 按 100us 节拍更新，而不是按功率级步长更新。
    add_block('simulink/Discrete/Zero-Order Hold', [modelName '/' blockName], ...
              'SampleTime', num2str(sampleTimeS, '%.12g'), ...
              'Position', position);
end

function add_log(modelName, variableName, sourcePort, position)
% 添加 To Workspace 记录块，统一用 timeseries 格式保存。
    blockPath = [modelName '/' variableName];
    add_block('simulink/Sinks/To Workspace', blockPath, ...
              'VariableName', variableName, ...
              'SaveFormat', 'Timeseries', ...
              'Position', position);
    add_line(modelName, sourcePort, [variableName '/1'], 'autorouting', 'on');
end

function delete_input_line(blockPath, portIndex)
% 删除指定输入端已有连线，用于把开环 duty 切换成控制算法 duty。
    portHandles = get_param(blockPath, 'PortHandles');
    lineHandle = get_param(portHandles.Inport(portIndex), 'Line');
    if lineHandle ~= -1
        delete_line(lineHandle);
    end
end
