function compare_ntp012_csv_with_sim(csvFile, simDurationS, targetVoltageV, targetCurrentA)
% compare_ntp012_csv_with_sim
% 对比 NTP012 上位机 CSV 实测趋势和 Simulink DCDC 平均模型短仿真趋势。
%
% 使用方式：
% 1. 在 MATLAB 中进入 E:\NTP012_mini\matlab\dcdc_sim。
% 2. 直接运行 compare_ntp012_csv_with_sim。
% 3. 脚本会读取默认 CSV，生成实测全程趋势图和 DCDC 使能后短仿真对比图。
%
% 注意：
% 1. CSV 中没有 duty、i_ref、PFM/HardPFM，所以本脚本只对齐 Vin、Vout、Iin、Iout 和故障趋势。
% 2. stack_voltage_v/stack_current_a 为 DCDC 输入侧，system_voltage_v/system_current_a 为 DCDC 输出侧。
% 3. 当前默认只仿真系统进入 SYSTEM_RUNNING 后的前 3 秒，避免长时间仿真过慢。

    if nargin < 1 || strlength(string(csvFile)) == 0
        csvFile = 'C:\Users\qianjin.chen\Downloads\NTP012_run_20260527_195100.csv';
    end

    if nargin < 2
        simDurationS = 3.0;
    end

    if nargin < 3
        targetVoltageV = 48.0;
    end

    if nargin < 4
        targetCurrentA = 10.0;
    end

    scriptDir = fileparts(mfilename('fullpath'));
    outputDir = fullfile(scriptDir, 'output');
    if exist(outputDir, 'dir') ~= 7
        mkdir(outputDir);
    end

    data = readtable(csvFile, 'VariableNamingRule', 'preserve');
    tAll = (double(data.timestamp_ms) - double(data.timestamp_ms(1))) ./ 1000.0;

    csvName = erase(string(get_file_name(csvFile)), ".csv");
    fullTrendPng = fullfile(outputDir, csvName + "_csv_full_trend.png");
    comparePng = fullfile(outputDir, csvName + "_sim_compare_first_" + erase(string(num2str(simDurationS)), ".") + "s.png");

    plot_csv_full_trend(data, tAll, fullTrendPng);

    [enableIndex, runLabel] = find_run_start_index(data);

    tEnable = tAll(enableIndex);
    tRelAll = tAll - tEnable;
    useMask = (tRelAll >= 0.0) & (tRelAll <= simDurationS);
    if nnz(useMask) < 2
        error('DCDC 使能后的 CSV 数据点太少，无法对齐仿真。');
    end

    run(fullfile(scriptDir, 'ntp012_init_params.m'));
    p = ntp012_param;
    simTime = (0:p.Ts:simDurationS).';

    csvVin = double(data.stack_voltage_v(useMask));
    csvIin = double(data.stack_current_a(useMask));
    csvVout = double(data.system_voltage_v(useMask));
    csvIout = double(data.system_current_a(useMask));
    csvEnableTime = tRelAll(useMask);

    vinCmd = interp1(csvEnableTime, csvVin, simTime, 'linear', 'extrap');
    measuredLoadOhm = csvVout ./ max(csvIout, 0.1);
    measuredLoadOhm = min(max(measuredLoadOhm, 5.0), 1000.0);
    rloadCmd = interp1(csvEnableTime, measuredLoadOhm, simTime, 'previous', 'extrap');

    scn = zeros(numel(simTime), 7);
    scn(:, 1) = vinCmd;
    scn(:, 2) = rloadCmd;
    scn(:, 3) = targetVoltageV;
    scn(:, 4) = targetCurrentA;
    scn(:, 5) = 1.0;
    scn(:, 6) = 0.0;
    scn(:, 7) = 0.0;
    scn_data = [simTime scn];

    modelName = 'NTP012_DCDC_Avg_Run_v1';
    try
        load_system(modelName);
    catch
        create_ntp012_dcdc_avg_runnable();
        load_system(modelName);
    end
    oldInitFcn = get_param(modelName, 'InitFcn');
    oldStopTime = get_param(modelName, 'StopTime');
    cleanupObj = onCleanup(@() restore_model_settings(modelName, oldInitFcn, oldStopTime));

    assignin('base', 'ntp012_param', ntp012_param);
    assignin('base', 'scn_data', scn_data);
    set_param(modelName, 'InitFcn', '');
    set_param(modelName, 'StopTime', num2str(simDurationS, '%.12g'));

    simOut = sim(modelName);
    simVout = get_sim_array(simOut, 'sim_vout', simDurationS);
    simIin = get_sim_array(simOut, 'sim_iin', simDurationS);
    simIout = calc_sim_iout_from_load(simVout, simTime, rloadCmd);
    simDuty = get_sim_array(simOut, 'sim_duty', simDurationS);
    simState = get_sim_array(simOut, 'sim_state', simDurationS);
    simError = get_sim_array(simOut, 'sim_error', simDurationS);
    simPfm = get_sim_array(simOut, 'sim_pfm', simDurationS);
    simPfmHard = get_sim_array(simOut, 'sim_pfm_hard', simDurationS);

    plot_compare(csvEnableTime, csvVin, csvIin, csvVout, csvIout, ...
                 simVout, simIin, simDuty, simState, simError, simPfm, simPfmHard, ...
                 targetVoltageV, targetCurrentA, comparePng);

    fprintf('CSV full trend: %s\n', fullTrendPng);
    fprintf('Simulation compare: %s\n', comparePng);
    fprintf('CSV window: %.3fs to %.3fs after %s\n', min(csvEnableTime), max(csvEnableTime), runLabel);
    fprintf('CSV max: Vout=%.3fV, Iout=%.3fA, Vin=%.3fV, Iin=%.3fA\n', ...
            max(csvVout), max(csvIout), max(csvVin), max(csvIin));
    fprintf('CSV power max: Pin=%.3fW, Pout=%.3fW\n', max(csvVin .* csvIin), max(csvVout .* csvIout));
    fprintf('SIM max: Vout=%.3fV, Iin=%.3fA, Iout=%.3fA, Duty=%.3f\n', ...
            max(simVout(:, 2)), max(simIin(:, 2)), max(simIout(:, 2)), max(simDuty(:, 2)));
    fprintf('SIM power max: Pin=%.3fW, Pout=%.3fW\n', max(interp1(simTime, vinCmd, simIin(:, 1), 'linear', 'extrap') .* simIin(:, 2)), max(simVout(:, 2) .* simIout(:, 2)));
end

function plot_csv_full_trend(data, tAll, outPng)
% plot_csv_full_trend
% 绘制 CSV 全程趋势，用于先看实测是否发生启停、保护或输入拉低。
    figureHandle = figure('Visible', 'off', 'Position', [100 100 1400 900]);

    subplot(4, 1, 1);
    plot(tAll, double(data.system_voltage_v), 'LineWidth', 1.2); hold on;
    plot(tAll, double(data.stack_voltage_v), 'LineWidth', 1.2);
    grid on; ylabel('V');
    legend('system Vout', 'stack Vin', 'Location', 'best');
    title('CSV 全程电压趋势');

    subplot(4, 1, 2);
    plot(tAll, double(data.system_current_a), 'LineWidth', 1.2); hold on;
    plot(tAll, double(data.stack_current_a), 'LineWidth', 1.2);
    grid on; ylabel('A');
    legend('system Iout', 'stack Iin', 'Location', 'best');

    subplot(4, 1, 3);
    stairs(tAll, double(data.dcdc_enable), 'LineWidth', 1.2); hold on;
    stairs(tAll, double(data.state_machine_state), 'LineWidth', 1.2);
    if has_table_var(data, 'system_status')
        runningFlag = double(string(data.system_status) == "SYSTEM_RUNNING");
        stairs(tAll, runningFlag, 'LineWidth', 1.2);
        legend('dcdc enable', 'state machine', 'SYSTEM_RUNNING', 'Location', 'best');
    else
        legend('dcdc enable', 'state machine', 'Location', 'best');
    end
    grid on; ylabel('state');

    subplot(4, 1, 4);
    stairs(tAll, double(data.current_fault_code), 'LineWidth', 1.2); hold on;
    stairs(tAll, double(data.dcdc_fault_code), 'LineWidth', 1.2);
    if has_table_var(data, 'active_fault_bits')
        stairs(tAll, double(data.active_fault_bits), 'LineWidth', 1.2);
        legend('current fault', 'dcdc fault', 'active fault bits', 'Location', 'best');
    else
        legend('current fault', 'dcdc fault', 'Location', 'best');
    end
    grid on; ylabel('fault'); xlabel('time / s');

    exportgraphics(figureHandle, outPng, 'Resolution', 150);
    close(figureHandle);
end

function plot_compare(csvT, csvVin, csvIin, csvVout, csvIout, ...
                      simVout, simIin, simDuty, simState, simError, simPfm, simPfmHard, ...
                      targetVoltageV, targetCurrentA, outPng)
% plot_compare
% 绘制 DCDC 使能后短窗口的实测和仿真对比。
    figureHandle = figure('Visible', 'off', 'Position', [100 100 1400 1000]);

    subplot(4, 1, 1);
    plot(csvT, csvVout, 'LineWidth', 1.4); hold on;
    plot(simVout(:, 1), simVout(:, 2), '--', 'LineWidth', 1.2);
    yline(targetVoltageV, ':', 'TargetV');
    grid on; ylabel('Vout / V');
    legend('CSV system_voltage_v', 'SIM Vout', 'TargetV', 'Location', 'best');
    title('DCDC 使能后短窗口：CSV vs Simulink');

    subplot(4, 1, 2);
    plot(csvT, csvVin, 'LineWidth', 1.4); hold on;
    plot(csvT, csvIin, 'LineWidth', 1.4);
    plot(simIin(:, 1), simIin(:, 2), '--', 'LineWidth', 1.2);
    yline(targetCurrentA, ':', 'TargetCurrent');
    grid on; ylabel('Vin / Iin');
    legend('CSV stack_voltage_v', 'CSV stack_current_a', 'SIM Iin', 'TargetCurrent', 'Location', 'best');

    subplot(4, 1, 3);
    plot(csvT, csvIout, 'LineWidth', 1.4); hold on;
    plot(simDuty(:, 1), simDuty(:, 2), '--', 'LineWidth', 1.2);
    grid on; ylabel('Iout / Duty');
    legend('CSV system_current_a', 'SIM duty', 'Location', 'best');

    subplot(4, 1, 4);
    stairs(simState(:, 1), simState(:, 2), 'LineWidth', 1.2); hold on;
    stairs(simError(:, 1), simError(:, 2), 'LineWidth', 1.2);
    stairs(simPfm(:, 1), simPfm(:, 2), 'LineWidth', 1.2);
    stairs(simPfmHard(:, 1), simPfmHard(:, 2), 'LineWidth', 1.2);
    grid on; ylabel('flag'); xlabel('time after dcdc enable / s');
    legend('SIM state', 'SIM error', 'SIM PFM', 'SIM HardPFM', 'Location', 'best');

    exportgraphics(figureHandle, outPng, 'Resolution', 150);
    close(figureHandle);
end

function value = get_sim_array(simOut, variableName, durationS)
% get_sim_array
% 从 SimulationOutput 或 base workspace 中读取 To Workspace 输出，并补齐时间列。
    try
        value = simOut.get(variableName);
    catch
        value = evalin('base', variableName);
    end

    if isa(value, 'timeseries')
        value = [value.Time(:) value.Data(:)];
    else
        value = double(value);
        if isvector(value)
            value = value(:);
        end

        if size(value, 2) == 1
            timeColumn = linspace(0.0, durationS, size(value, 1)).';
            value = [timeColumn value];
        end
    end
end

function simIout = calc_sim_iout_from_load(simVout, simTime, rloadCmd)
% calc_sim_iout_from_load
% 根据同一仿真场景的负载电阻计算输出电流，避免把输入电感电流误读成输出电流。
    rloadAtSim = interp1(simTime, rloadCmd, simVout(:, 1), 'previous', 'extrap');
    rloadAtSim = max(rloadAtSim, 1.0);
    simIout = [simVout(:, 1), simVout(:, 2) ./ rloadAtSim];
end

function [runIndex, runLabel] = find_run_start_index(data)
% find_run_start_index
% 优先使用 system_status 判断真实运行段；旧日志缺少该字段时回退到 dcdc_enable。
    if has_table_var(data, 'system_status')
        runIndex = find(string(data.system_status) == "SYSTEM_RUNNING", 1, 'first');
        if ~isempty(runIndex)
            runLabel = 'SYSTEM_RUNNING';
            return;
        end
    end

    if has_table_var(data, 'dcdc_enable')
        runIndex = find(double(data.dcdc_enable) > 0.5, 1, 'first');
        if ~isempty(runIndex)
            runLabel = 'dcdc_enable';
            return;
        end
    end

    error('CSV 中没有找到 SYSTEM_RUNNING 或 dcdc_enable=1 的运行片段，无法建立 DCDC 仿真对齐窗口。');
end

function result = has_table_var(data, varName)
% has_table_var
% 判断 CSV 表格是否包含某列，便于兼容不同版本导出的诊断包。
    result = ismember(varName, data.Properties.VariableNames);
end

function restore_model_settings(modelName, initFcn, stopTime)
% restore_model_settings
% 恢复模型临时参数，避免对 .slx 文件产生额外保存修改。
    if bdIsLoaded(modelName)
        set_param(modelName, 'InitFcn', initFcn);
        set_param(modelName, 'StopTime', stopTime);
        close_system(modelName, 0);
    end
end

function name = get_file_name(filePath)
% get_file_name
% 返回不含目录的文件名，兼容 MATLAB 字符串和 char 输入。
    [~, baseName, extName] = fileparts(char(filePath));
    name = [baseName extName];
end
