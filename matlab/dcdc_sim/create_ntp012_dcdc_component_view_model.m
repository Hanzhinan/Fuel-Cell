function create_ntp012_dcdc_component_view_model()
% create_ntp012_dcdc_component_view_model
% 生成 NTP012 DCDC 的器件可视版模型。
%
% 这个模型的目标是“看清楚器件在哪里”，不是替代平均模型做控制算法校准。
% 顶层直接摆出 Vin、Cin、L1、MOS 组、二极管、Cout、Rload 和测量点。
% 目前 PWM 使用固定占空比脉冲，后续再接入 CtrlISR 的 duty 输出。

    bdclose('all');

    modelName = 'NTP012_DCDC_Component_View_v1';
    modelPath = 'E:/NTP012_mini/matlab/dcdc_sim/NTP012_DCDC_Component_View_v1.slx';

    scriptDir = fileparts(mfilename('fullpath'));
    run(fullfile(scriptDir, 'ntp012_init_params.m'));
    p = ntp012_param;

    if exist(modelPath, 'file') == 2
        delete(modelPath);
    end

    load_system('powerlib');
    new_system(modelName);

    add_title(modelName);

    srcDc = sprintf('powerlib/Electrical\nSources/DC Voltage Source');
    srcMos = sprintf('powerlib/Power\nElectronics/Mosfet');
    srcDiode = sprintf('powerlib/Power\nElectronics/Diode');

    % 电力系统离散求解器。这个器件视图只用于短时间观察，不用于长时间日志对齐。
    add_block('powerlib/powergui', [modelName '/powergui_Discrete_1us'], ...
              'Position', [760 35 910 80]);
    safe_set([modelName '/powergui_Discrete_1us'], 'SimulationMode', 'Discrete');
    safe_set([modelName '/powergui_Discrete_1us'], 'SampleTime', '1e-6');

    % Boost 主功率通路：Vin -> Iin采样 -> L1 -> 开关节点 -> Diode -> Io采样 -> Vout。
    add_block(srcDc, [modelName '/Vin_Source_19p6V'], ...
              'Amplitude', '19.6', ...
              'Position', [65 245 120 325]);

    add_block('powerlib/Measurements/Current Measurement', [modelName '/Iin_Current_Measure'], ...
              'Position', [170 205 220 245]);

    add_block('powerlib/Elements/Series RLC Branch', [modelName '/L1_15uH_DCR_2p6mOhm'], ...
              'BranchType', 'RL', ...
              'Resistance', num2str(p.rL, '%.12g'), ...
              'Inductance', num2str(p.L, '%.12g'), ...
              'Position', [270 205 360 245]);

    add_block(srcMos, [modelName '/MOS_Boost_2P_EQ_RdsOn_6mOhm'], ...
              'Ron', num2str(p.mosRdsOnEq, '%.12g'), ...
              'Position', [455 270 535 350]);

    add_block(srcDiode, [modelName '/Boost_Diode_SL20100DS'], ...
              'Vf', num2str(p.diodeVf, '%.12g'), ...
              'Position', [610 205 690 245]);

    add_block('powerlib/Measurements/Current Measurement', [modelName '/Io_Current_Measure'], ...
              'Position', [745 205 795 245]);

    % 输入输出电容和负载：用独立器件块摆出来，便于和原理图/BOM 对照。
    add_block('powerlib/Elements/Series RLC Branch', [modelName '/Cin_940uF_ESR_40mOhm'], ...
              'BranchType', 'RC', ...
              'Resistance', num2str(p.ESR_Cin, '%.12g'), ...
              'Capacitance', num2str(p.Cin, '%.12g'), ...
              'Position', [205 350 285 430]);

    add_block('powerlib/Elements/Series RLC Branch', [modelName '/Cout_1520uF_ESR_35mOhm'], ...
              'BranchType', 'RC', ...
              'Resistance', num2str(p.ESR_Cout, '%.12g'), ...
              'Capacitance', num2str(p.Cout, '%.12g'), ...
              'Position', [890 350 970 430]);

    add_block('powerlib/Elements/Series RLC Branch', [modelName '/Rload_Electronic_Load_1000Ohm'], ...
              'BranchType', 'R', ...
              'Resistance', '1000.0', ...
              'Position', [1090 350 1170 430]);

    % 电压测量点：输入侧和输出侧分开，Scope 上也分开显示。
    add_block('powerlib/Measurements/Voltage Measurement', [modelName '/Vin_Voltage_Measure'], ...
              'Position', [150 105 215 150]);

    add_block('powerlib/Measurements/Voltage Measurement', [modelName '/Vout_Voltage_Measure'], ...
              'Position', [940 105 1005 150]);

    % 固定 PWM 只用于让 MOS 有清晰的门极输入。控制算法校准仍看平均模型。
    add_block('simulink/Sources/Pulse Generator', [modelName '/PWM_100kHz_Fixed_Duty_Demo'], ...
              'Amplitude', '1', ...
              'Period', '1e-5', ...
              'PulseWidth', '60', ...
              'Position', [300 460 430 500]);

    add_block('simulink/Sinks/Scope', [modelName '/Scope_Vin_Vout_Iin_Io'], ...
              'NumInputPorts', '4', ...
              'Position', [1250 120 1410 245]);

    % 连接主功率回路。
    connect_pair(modelName, 'Vin_Source_19p6V', 'RConn', 1, 'Iin_Current_Measure', 'LConn', 1);
    connect_pair(modelName, 'Iin_Current_Measure', 'RConn', 1, 'L1_15uH_DCR_2p6mOhm', 'LConn', 1);
    connect_pair(modelName, 'L1_15uH_DCR_2p6mOhm', 'RConn', 1, 'Boost_Diode_SL20100DS', 'LConn', 1);
    connect_pair(modelName, 'Boost_Diode_SL20100DS', 'RConn', 1, 'Io_Current_Measure', 'LConn', 1);

    % 开关节点到 MOS，再到地线。
    connect_pair(modelName, 'L1_15uH_DCR_2p6mOhm', 'RConn', 1, 'MOS_Boost_2P_EQ_RdsOn_6mOhm', 'LConn', 1);
    connect_pair(modelName, 'MOS_Boost_2P_EQ_RdsOn_6mOhm', 'RConn', 1, 'Vin_Source_19p6V', 'LConn', 1);

    % 输入电容接在 Vin 和地之间。
    connect_pair(modelName, 'Vin_Source_19p6V', 'RConn', 1, 'Cin_940uF_ESR_40mOhm', 'LConn', 1);
    connect_pair(modelName, 'Cin_940uF_ESR_40mOhm', 'RConn', 1, 'Vin_Source_19p6V', 'LConn', 1);

    % 输出节点接输出电容和电子负载。
    connect_pair(modelName, 'Io_Current_Measure', 'RConn', 1, 'Cout_1520uF_ESR_35mOhm', 'LConn', 1);
    connect_pair(modelName, 'Cout_1520uF_ESR_35mOhm', 'RConn', 1, 'Vin_Source_19p6V', 'LConn', 1);
    connect_pair(modelName, 'Io_Current_Measure', 'RConn', 1, 'Rload_Electronic_Load_1000Ohm', 'LConn', 1);
    connect_pair(modelName, 'Rload_Electronic_Load_1000Ohm', 'RConn', 1, 'Vin_Source_19p6V', 'LConn', 1);

    % 测量点连接。
    connect_pair(modelName, 'Vin_Source_19p6V', 'RConn', 1, 'Vin_Voltage_Measure', 'LConn', 1);
    connect_pair(modelName, 'Vin_Voltage_Measure', 'LConn', 2, 'Vin_Source_19p6V', 'LConn', 1);
    connect_pair(modelName, 'Io_Current_Measure', 'RConn', 1, 'Vout_Voltage_Measure', 'LConn', 1);
    connect_pair(modelName, 'Vout_Voltage_Measure', 'LConn', 2, 'Vin_Source_19p6V', 'LConn', 1);

    % PWM 门极和测量信号。
    add_line(modelName, 'PWM_100kHz_Fixed_Duty_Demo/1', 'MOS_Boost_2P_EQ_RdsOn_6mOhm/1', 'autorouting', 'on');
    add_line(modelName, 'Vin_Voltage_Measure/1', 'Scope_Vin_Vout_Iin_Io/1', 'autorouting', 'on');
    add_line(modelName, 'Vout_Voltage_Measure/1', 'Scope_Vin_Vout_Iin_Io/2', 'autorouting', 'on');
    add_line(modelName, 'Iin_Current_Measure/1', 'Scope_Vin_Vout_Iin_Io/3', 'autorouting', 'on');
    add_line(modelName, 'Io_Current_Measure/1', 'Scope_Vin_Vout_Iin_Io/4', 'autorouting', 'on');

    add_notes(modelName);

    set_param(modelName, ...
              'SolverType', 'Fixed-step', ...
              'Solver', 'FixedStepDiscrete', ...
              'FixedStep', '1e-6', ...
              'StopTime', '0.002');

    save_system(modelName, modelPath);
    close_system(modelName, 0);
    fprintf('Created component view model: %s\n', modelPath);
end

function connect_pair(modelName, blockA, portGroupA, portIndexA, blockB, portGroupB, portIndexB)
% connect_pair
% 使用端口句柄连接 Specialized Power Systems 器件端口。
    phA = get_param([modelName '/' blockA], 'PortHandles');
    phB = get_param([modelName '/' blockB], 'PortHandles');
    portA = phA.(portGroupA);
    portB = phB.(portGroupB);
    add_line(modelName, portA(portIndexA), portB(portIndexB), 'autorouting', 'on');
end

function safe_set(blockPath, name, value)
% safe_set
% 设置可选参数。不同 MATLAB 版本参数枚举可能略有差异，失败时不影响看图。
    try
        set_param(blockPath, name, value);
    catch
    end
end

function add_title(modelName)
% add_title
% 添加顶层阅读说明。
    text = sprintf(['NTP012 DCDC 器件可视版\n', ...
                    '用于看清硬件器件和测量点：Vin -> Cin -> L1 -> MOS/Diode -> Cout/Rload。']);
    note = Simulink.Annotation(modelName, text);
    note.Position = [55 30 620 75];
end

function add_notes(modelName)
% add_notes
% 添加关键参数说明，便于和 BOM、原理图、实测日志对照。
    n1 = Simulink.Annotation(modelName, sprintf(['说明：\n', ...
        '1. 这是器件视图，方便看 MOS、电感、电容、电阻和测量点。\n', ...
        '2. 固定 PWM 仅用于演示门极输入，不代表当前固件控制算法。\n', ...
        '3. 算法校准仍以 NTP012_DCDC_Avg_Run_v1 / Teaching_v1 为准。']));
    n1.Position = [55 525 520 610];

    n2 = Simulink.Annotation(modelName, sprintf(['当前器件参数：\n', ...
        'L1=15uH, DCR=2.6mOhm\n', ...
        'Cin=940uF, ESR=40mOhm 占位\n', ...
        'Cout=1520uF, ESR=35mOhm 占位\n', ...
        'Boost MOS 等效 Rds_on=6mOhm\n', ...
        'Diode Vf=0.55V, Rload=1000Ohm']));
    n2.Position = [610 525 1070 630];
end
