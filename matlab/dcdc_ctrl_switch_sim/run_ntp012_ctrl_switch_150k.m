% run_ntp012_ctrl_switch_150k
% 运行“DCDC 控制算法 + 150kHz 开关级 Boost 功率级”联调模型。
%
% 使用方式：
% 1. 先运行 create_ntp012_ctrl_switch_150k 生成模型。
% 2. 修改本脚本 caseCfg 中的 Vin、负载、目标电压、电流限值。
% 3. 运行本脚本查看 Vout、Iin、Iout、duty、状态和故障。

clearvars;
bdclose('all');

scriptDir = fileparts(mfilename('fullpath'));
cd(scriptDir);

modelName = 'NTP012_DCDC_Ctrl_Switch_150k';
modelPath = fullfile(scriptDir, [modelName '.slx']);
if ~isfile(modelPath)
    create_ntp012_ctrl_switch_150k;
end

caseCfg.vinV = 24.09;
caseCfg.rloadOhm = 20.0;
caseCfg.targetV = 48.0;
caseCfg.targetCurrentA = 14.0;
caseCfg.stopTimeS = 0.08;
caseCfg.validWindowS = 0.005;

load_system(modelName);

set_param(modelName, 'StopTime', num2str(caseCfg.stopTimeS, '%.12g'));
set_param([modelName '/DC Voltage Source'], ...
          'Amplitude', num2str(caseCfg.vinV, '%.12g'));
set_param([modelName '/Ctrl_VinConst'], ...
          'Value', num2str(caseCfg.vinV, '%.12g'));
set_param([modelName '/Parallel RLC Branch2'], ...
          'Resistance', num2str(caseCfg.rloadOhm, '%.12g'));
set_param([modelName '/Parallel RLC Branch1'], ...
          'InitialVoltage', num2str(caseCfg.vinV, '%.12g'));
set_param([modelName '/Series RLC Branch'], ...
          'SetiL0', 'off', ...
          'InitialCurrent', '0');
set_param([modelName '/Ctrl_TargetVConst'], ...
          'Value', num2str(caseCfg.targetV, '%.12g'));
set_param([modelName '/Ctrl_TargetIConst'], ...
          'Value', num2str(caseCfg.targetCurrentA, '%.12g'));

simOut = sim(modelName, 'ReturnWorkspaceOutputs', 'on');
close_system(modelName, 0);

vout = simOut.get('ctrlswitch_vout');
iin = simOut.get('ctrlswitch_iin');
iout = simOut.get('ctrlswitch_iout');
duty = simOut.get('ctrlswitch_duty');
state = simOut.get('ctrlswitch_state');
errorCode = simOut.get('ctrlswitch_error');
iRef = simOut.get('ctrlswitch_iref');
pfm = simOut.get('ctrlswitch_pfm');
pfmHard = simOut.get('ctrlswitch_pfm_hard');

voutData = squeeze(vout.Data);
iinData = squeeze(iin.Data);
ioutData = squeeze(iout.Data);
dutyData = squeeze(duty.Data);
stateData = squeeze(state.Data);
errorData = squeeze(errorCode.Data);
iRefData = squeeze(iRef.Data);
pfmData = squeeze(pfm.Data);
pfmHardData = squeeze(pfmHard.Data);

vMask = vout.Time >= max(vout.Time(end) - caseCfg.validWindowS, vout.Time(1));
iinMask = iin.Time >= max(iin.Time(end) - caseCfg.validWindowS, iin.Time(1));
ioutMask = iout.Time >= max(iout.Time(end) - caseCfg.validWindowS, iout.Time(1));

fprintf('=== NTP012 Ctrl + Switch 150kHz ===\n');
fprintf('Model = %s\n', modelPath);
fprintf('Vin = %.2f V, Rload = %.2f ohm, TargetV = %.2f V, TargetI = %.2f A, Stop = %.3f s\n', ...
        caseCfg.vinV, caseCfg.rloadOhm, caseCfg.targetV, caseCfg.targetCurrentA, caseCfg.stopTimeS);
fprintf('VOUT_END = %.3f V\n', voutData(end));
fprintf('VOUT_LAST_5MS_AVG = %.3f V\n', mean(voutData(vMask)));
fprintf('VOUT_LAST_5MS_MAX = %.3f V\n', max(voutData(vMask)));
fprintf('IIN_LAST_5MS_AVG = %.3f A\n', mean(abs(iinData(iinMask))));
fprintf('IIN_LAST_5MS_PEAK = %.3f A\n', max(abs(iinData(iinMask))));
fprintf('IOUT_LAST_5MS_AVG = %.3f A\n', mean(abs(ioutData(ioutMask))));
fprintf('IOUT_LAST_5MS_PEAK = %.3f A\n', max(abs(ioutData(ioutMask))));
fprintf('DUTY_END = %.4f\n', dutyData(end));
fprintf('IREF_END = %.3f A\n', iRefData(end));
fprintf('STATE_END = %.0f\n', stateData(end));
fprintf('ERROR_END = %.0f\n', errorData(end));
fprintf('PFM_COUNT = %d\n', nnz(pfmData > 0.5));
fprintf('PFM_HARD_COUNT = %d\n', nnz(pfmHardData > 0.5));
fprintf('PIN_LAST_5MS_AVG = %.3f W\n', caseCfg.vinV * mean(abs(iinData(iinMask))));
fprintf('POUT_LAST_5MS_AVG = %.3f W\n', mean(abs(voutData(vMask))) * mean(abs(ioutData(ioutMask))));

plot_result(scriptDir, vout, iin, iout, duty, state, errorCode);

function plot_result(scriptDir, vout, iin, iout, duty, state, errorCode)
% 保存一张简洁曲线图，避免每次手动打开多个 Scope。
    fig = figure('Name', 'NTP012 Ctrl Switch 150kHz', 'Visible', 'off');
    tiledlayout(fig, 5, 1);

    nexttile;
    plot(vout.Time, squeeze(vout.Data), 'LineWidth', 1.1);
    grid on;
    ylabel('Vout/V');

    nexttile;
    plot(iin.Time, squeeze(iin.Data), 'LineWidth', 1.1);
    grid on;
    ylabel('Iin/A');

    nexttile;
    plot(iout.Time, squeeze(iout.Data), 'LineWidth', 1.1);
    grid on;
    ylabel('Iout/A');

    nexttile;
    plot(duty.Time, squeeze(duty.Data), 'LineWidth', 1.1);
    grid on;
    ylabel('Duty');

    nexttile;
    stairs(state.Time, squeeze(state.Data), 'LineWidth', 1.1);
    hold on;
    stairs(errorCode.Time, squeeze(errorCode.Data), 'LineWidth', 1.1);
    grid on;
    ylabel('State/Error');
    xlabel('Time/s');
    legend('state', 'error', 'Location', 'best');

    plotPath = fullfile(scriptDir, 'NTP012_DCDC_Ctrl_Switch_150k_result.png');
    exportgraphics(fig, plotPath, 'Resolution', 160);
    close(fig);
    fprintf('结果图：%s\n', plotPath);
end
