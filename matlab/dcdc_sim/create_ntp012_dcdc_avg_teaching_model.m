function create_ntp012_dcdc_avg_teaching_model()
% create_ntp012_dcdc_avg_teaching_model
% 生成 NTP012 DCDC 平均模型的展开教学版。
%
% 这个脚本不改变底层固件源码，也不替代原来的可运行模型。
% 它复用 NTP012_DCDC_Avg_Run_v1 里的 CtrlISR 和 PlantAvg 算法块，
% 只把顶层连接拆得更清楚，方便新手直接看到：
% 1) 场景输入从哪里来；
% 2) ADC 采样/延迟在控制前面；
% 3) DCDC 控制核心输出哪些量；
% 4) PWM duty 怎样进入 Boost 平均功率级；
% 5) 电压、电流、PFM、状态故障分别看哪个示波器。

    bdclose('all');

    modelName = 'NTP012_DCDC_Avg_Teaching_v1';
    modelPath = 'E:/NTP012_mini/matlab/dcdc_sim/NTP012_DCDC_Avg_Teaching_v1.slx';
    sourceModel = 'NTP012_DCDC_Avg_Run_v1';
    sourcePath = 'E:/NTP012_mini/matlab/dcdc_sim/NTP012_DCDC_Avg_Run_v1.slx';

    scriptDir = fileparts(mfilename('fullpath'));
    run(fullfile(scriptDir, 'ntp012_init_params.m'));
    p = ntp012_param;
    assignin('base', 'ntp012_param', ntp012_param);
    assignin('base', 'scn_data', scn_data);

    if exist(sourcePath, 'file') ~= 2
        create_ntp012_dcdc_avg_runnable();
    end

    if exist(modelPath, 'file') == 2
        delete(modelPath);
    end

    load_system(sourcePath);
    new_system(modelName);

    add_header(modelName);

    % 场景输入：来自 ntp012_init_params.m 生成的 scn_data。
    add_block('simulink/Sources/From Workspace', [modelName '/01_Scenario_From_Workspace'], ...
              'VariableName', 'scn_data', ...
              'Position', [40 110 230 155]);
    add_block('simulink/Signal Routing/Demux', [modelName '/01_Demux_Scenario'], ...
              'Outputs', '7', ...
              'Position', [270 75 275 215]);

    % ADC 采样：第一版只做 1 tick 延迟，后续可以在这里继续加滤波、量化和零点偏置。
    add_delay(modelName, '02_ADC_Vin_Delay',  [470 55 530 85],  num2str(scn_data(1, 2), '%.12g'));
    add_delay(modelName, '02_ADC_Vout_Delay', [470 95 530 125], '0.0');
    add_delay(modelName, '02_ADC_Iin_Delay',  [470 135 530 165], '0.0');
    add_delay(modelName, '02_ADC_Iout_Delay', [470 175 530 205], '0.0');

    % 控制输入打包：端口顺序保持和 CtrlISR 完全一致，避免改变控制算法。
    add_block('simulink/Signal Routing/Mux', [modelName '/03_Mux_Ctrl_Input'], ...
              'Inputs', '9', ...
              'Position', [640 45 645 225]);
    add_block([sourceModel '/CtrlISR'], [modelName '/03_DCDC_Control_Core_CtrlISR'], ...
              'Position', [700 80 920 195]);
    add_block('simulink/Signal Routing/Demux', [modelName '/03_Demux_Ctrl_Output'], ...
              'Outputs', '8', ...
              'Position', [970 55 975 235]);

    % PWM 侧：先保留一个可见的 duty 限幅块，再通过 1 tick 延迟进入功率级。
    add_block('simulink/Discontinuities/Saturation', [modelName '/04_PWM_Duty_Limit_0_to_0p95'], ...
              'LowerLimit', '0.0', ...
              'UpperLimit', '0.95', ...
              'Position', [1045 55 1110 85]);
    add_delay(modelName, '04_PWM_One_Tick_Delay', [1160 55 1225 85], '0.0');
    add_delay(modelName, '04_Iref_One_Tick_Delay', [1160 105 1225 135], '0.0');

    % Boost 平均功率级：PlantAvg 使用上一拍 i_ref 约束平均电感电流，避免把切换数值尖峰误当成真实电流。
    add_block('simulink/Signal Routing/Mux', [modelName '/05_Mux_Plant_Input'], ...
              'Inputs', '4', ...
              'Position', [640 315 645 405]);
    add_block([sourceModel '/PlantAvg'], [modelName '/05_Boost_Average_PowerStage_PlantAvg'], ...
              'Position', [700 315 920 385]);
    add_block('simulink/Signal Routing/Demux', [modelName '/05_Demux_Plant_Output'], ...
              'Outputs', '4', ...
              'Position', [970 305 975 395]);

    % 分组示波器：每个 Scope 只看一类信号，避免一堆线混在一起。
    add_scope(modelName, '06_Scope_Voltage_Target_Vin_Vout', [1240 130 1445 200], 3);
    add_scope(modelName, '06_Scope_Current_Target_Iin_Iout_Iref', [1240 230 1445 315], 4);
    add_scope(modelName, '06_Scope_PWM_PFM_DCM', [1240 345 1445 430], 4);
    add_scope(modelName, '06_Scope_State_And_Fault', [1240 460 1445 560], 5);

    % 工作区输出：保留脚本自动分析需要的数据。
    add_workspace_sink(modelName, '07_ws_vout', 'sim_vout', [1500 120 1615 140]);
    add_workspace_sink(modelName, '07_ws_iin', 'sim_iin', [1500 155 1615 175]);
    add_workspace_sink(modelName, '07_ws_duty', 'sim_duty', [1500 190 1615 210]);
    add_workspace_sink(modelName, '07_ws_state', 'sim_state', [1500 225 1615 245]);
    add_workspace_sink(modelName, '07_ws_error', 'sim_error', [1500 260 1615 280]);
    add_workspace_sink(modelName, '07_ws_pfm', 'sim_pfm', [1500 295 1615 315]);
    add_workspace_sink(modelName, '07_ws_iin_ctrl', 'sim_iin_ctrl', [1500 330 1615 350]);
    add_workspace_sink(modelName, '07_ws_pfm_hard', 'sim_pfm_hard', [1500 365 1615 385]);

    % 场景输入拆分。
    add_line_named(modelName, '01_Scenario_From_Workspace/1', '01_Demux_Scenario/1', 'scenario_vector');

    % 功率级输入：Vin、Rload 来自场景，Duty 和 i_ref 来自控制输出。
    add_line_named(modelName, '01_Demux_Scenario/1', '05_Mux_Plant_Input/1', 'Vin_command_V');
    add_line_named(modelName, '04_PWM_One_Tick_Delay/1', '05_Mux_Plant_Input/2', 'Duty_to_power_stage');
    add_line_named(modelName, '01_Demux_Scenario/2', '05_Mux_Plant_Input/3', 'Rload_ohm');
    add_line_named(modelName, '04_Iref_One_Tick_Delay/1', '05_Mux_Plant_Input/4', 'Iref_to_power_stage');
    add_line_named(modelName, '05_Mux_Plant_Input/1', '05_Boost_Average_PowerStage_PlantAvg/1', 'plant_input_vector');
    add_line_named(modelName, '05_Boost_Average_PowerStage_PlantAvg/1', '05_Demux_Plant_Output/1', 'plant_output_vector');

    % ADC 采样反馈：把功率级真实量变成控制器看到的测量量。
    add_line_named(modelName, '05_Demux_Plant_Output/1', '02_ADC_Vin_Delay/1', 'Vin_real_V');
    add_line_named(modelName, '05_Demux_Plant_Output/2', '02_ADC_Vout_Delay/1', 'Vout_real_V');
    add_line_named(modelName, '05_Demux_Plant_Output/3', '02_ADC_Iin_Delay/1', 'Iin_real_A');
    add_line_named(modelName, '05_Demux_Plant_Output/4', '02_ADC_Iout_Delay/1', 'Iout_real_A');

    % 控制器输入：端口顺序是 vin/vout/iin/iout/targetV/targetI/start/soft/hard。
    add_line_named(modelName, '02_ADC_Vin_Delay/1', '03_Mux_Ctrl_Input/1', 'Vin_meas_V');
    add_line_named(modelName, '02_ADC_Vout_Delay/1', '03_Mux_Ctrl_Input/2', 'Vout_meas_V');
    add_line_named(modelName, '02_ADC_Iin_Delay/1', '03_Mux_Ctrl_Input/3', 'Iin_meas_A');
    add_line_named(modelName, '02_ADC_Iout_Delay/1', '03_Mux_Ctrl_Input/4', 'Iout_meas_A');
    add_line_named(modelName, '01_Demux_Scenario/3', '03_Mux_Ctrl_Input/5', 'TargetV_V');
    add_line_named(modelName, '01_Demux_Scenario/4', '03_Mux_Ctrl_Input/6', 'TargetCurrent_A');
    add_line_named(modelName, '01_Demux_Scenario/5', '03_Mux_Ctrl_Input/7', 'StartCmd');
    add_line_named(modelName, '01_Demux_Scenario/6', '03_Mux_Ctrl_Input/8', 'SoftStopCmd');
    add_line_named(modelName, '01_Demux_Scenario/7', '03_Mux_Ctrl_Input/9', 'HardStopCmd');
    add_line_named(modelName, '03_Mux_Ctrl_Input/1', '03_DCDC_Control_Core_CtrlISR/1', 'ctrl_input_vector');
    add_line_named(modelName, '03_DCDC_Control_Core_CtrlISR/1', '03_Demux_Ctrl_Output/1', 'ctrl_output_vector');

    % PWM 输出路径：duty 输出先限幅，再延迟一个控制周期进入功率级。
    add_line_named(modelName, '03_Demux_Ctrl_Output/1', '04_PWM_Duty_Limit_0_to_0p95/1', 'Duty_cmd');
    add_line_named(modelName, '04_PWM_Duty_Limit_0_to_0p95/1', '04_PWM_One_Tick_Delay/1', 'Duty_limited');
    add_line_named(modelName, '03_Demux_Ctrl_Output/5', '04_Iref_One_Tick_Delay/1', 'Iref_cmd');

    % 示波器：电压组。
    add_line_named(modelName, '01_Demux_Scenario/3', '06_Scope_Voltage_Target_Vin_Vout/1', 'TargetV_V');
    add_line_named(modelName, '02_ADC_Vin_Delay/1', '06_Scope_Voltage_Target_Vin_Vout/2', 'Vin_meas_V');
    add_line_named(modelName, '02_ADC_Vout_Delay/1', '06_Scope_Voltage_Target_Vin_Vout/3', 'Vout_meas_V');

    % 示波器：电流组。
    add_line_named(modelName, '01_Demux_Scenario/4', '06_Scope_Current_Target_Iin_Iout_Iref/1', 'TargetCurrent_A');
    add_line_named(modelName, '02_ADC_Iin_Delay/1', '06_Scope_Current_Target_Iin_Iout_Iref/2', 'Iin_meas_A');
    add_line_named(modelName, '02_ADC_Iout_Delay/1', '06_Scope_Current_Target_Iin_Iout_Iref/3', 'Iout_meas_A');
    add_line_named(modelName, '03_Demux_Ctrl_Output/5', '06_Scope_Current_Target_Iin_Iout_Iref/4', 'Iref_A');

    % 示波器：PWM / PFM / DCM 组。
    add_line_named(modelName, '03_Demux_Ctrl_Output/1', '06_Scope_PWM_PFM_DCM/1', 'Duty_cmd');
    add_line_named(modelName, '03_Demux_Ctrl_Output/6', '06_Scope_PWM_PFM_DCM/2', 'PFM_active');
    add_line_named(modelName, '03_Demux_Ctrl_Output/8', '06_Scope_PWM_PFM_DCM/3', 'PFM_hard_active');
    add_line_named(modelName, '03_Demux_Ctrl_Output/4', '06_Scope_PWM_PFM_DCM/4', 'DCM_mode');

    % 示波器：状态 / 故障组。
    add_line_named(modelName, '03_Demux_Ctrl_Output/2', '06_Scope_State_And_Fault/1', 'DCDC_state_code');
    add_line_named(modelName, '03_Demux_Ctrl_Output/3', '06_Scope_State_And_Fault/2', 'DCDC_error_code');
    add_line_named(modelName, '01_Demux_Scenario/5', '06_Scope_State_And_Fault/3', 'StartCmd');
    add_line_named(modelName, '01_Demux_Scenario/6', '06_Scope_State_And_Fault/4', 'SoftStopCmd');
    add_line_named(modelName, '01_Demux_Scenario/7', '06_Scope_State_And_Fault/5', 'HardStopCmd');

    % 工作区输出。
    add_line_named(modelName, '02_ADC_Vout_Delay/1', '07_ws_vout/1', 'sim_vout');
    add_line_named(modelName, '02_ADC_Iin_Delay/1', '07_ws_iin/1', 'sim_iin');
    add_line_named(modelName, '03_Demux_Ctrl_Output/1', '07_ws_duty/1', 'sim_duty');
    add_line_named(modelName, '03_Demux_Ctrl_Output/2', '07_ws_state/1', 'sim_state');
    add_line_named(modelName, '03_Demux_Ctrl_Output/3', '07_ws_error/1', 'sim_error');
    add_line_named(modelName, '03_Demux_Ctrl_Output/6', '07_ws_pfm/1', 'sim_pfm');
    add_line_named(modelName, '03_Demux_Ctrl_Output/7', '07_ws_iin_ctrl/1', 'sim_iin_ctrl');
    add_line_named(modelName, '03_Demux_Ctrl_Output/8', '07_ws_pfm_hard/1', 'sim_pfm_hard');

    set_param(modelName, ...
              'SolverType', 'Fixed-step', ...
              'Solver', 'FixedStepDiscrete', ...
              'FixedStep', '1e-4', ...
              'StopTime', num2str(p.simStopTime, '%.12g'), ...
              'InitFcn', 'ntp012_init_params;');

    save_system(modelName, modelPath);
    close_system(modelName, 0);
    close_system(sourceModel, 0);

    fprintf('Created teaching model: %s\n', modelPath);
end

function add_delay(modelName, blockName, position, initialCondition)
% add_delay
% 添加一个可见的 1 tick 延迟块，用于表达采样或 PWM 更新延迟。
    add_block('simulink/Discrete/Unit Delay', [modelName '/' blockName], ...
              'InitialCondition', initialCondition, ...
              'Position', position);
end

function add_scope(modelName, blockName, position, inputCount)
% add_scope
% 添加分组示波器，每个示波器只接一类信号。
    add_block('simulink/Sinks/Scope', [modelName '/' blockName], ...
              'Position', position);
    set_param([modelName '/' blockName], 'NumInputPorts', num2str(inputCount));
end

function add_workspace_sink(modelName, blockName, variableName, position)
% add_workspace_sink
% 添加 To Workspace 块，便于脚本自动读取仿真结果。
    add_block('simulink/Sinks/To Workspace', [modelName '/' blockName], ...
              'VariableName', variableName, ...
              'SaveFormat', 'Array', ...
              'Position', position);
end

function add_line_named(modelName, src, dst, signalName)
% add_line_named
% 连接两个端口，并给线命名。线名会直接显示在 Simulink 图上，方便识别。
    lineHandle = add_line(modelName, src, dst, 'autorouting', 'on');
    if ~isempty(signalName)
        set_param(lineHandle, 'Name', signalName);
    end
end

function add_header(modelName)
% add_header
% 在模型顶部添加中文说明，避免打开模型时不知道先看哪里。
    try
        titleText = sprintf(['NTP012 DCDC 平均模型 - 展开教学版\n', ...
                             '阅读顺序：01 场景输入 -> 02 ADC采样 -> 03 控制核心 -> 04 PWM延时 -> 05 Boost平均功率级 -> 06 分组示波器']);
        note = Simulink.Annotation(modelName, titleText);
        note.Position = [40 15 920 50];
    catch
        % 注释块只用于阅读辅助，创建失败不影响模型运行。
    end
end
