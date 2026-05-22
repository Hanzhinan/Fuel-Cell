function create_ntp012_dcdc_avg_model()
% create_ntp012_dcdc_avg_model
% 作用：
% 1) 按 NTP012 mini 当前底层控制节拍创建 Simulink 平均 Boost 仿真骨架；
% 2) 自动建立顶层四个子系统和基础信号连线；
% 3) 生成参数结构体 param，便于后续对齐固件阈值与硬件实测参数。
%
% 使用方式（MATLAB/Simulink 2025）：
% 1) 打开 MATLAB 当前目录到本文件所在目录；
% 2) 运行：create_ntp012_dcdc_avg_model
% 3) 将打开的模型另存并补充各子系统内部实现。

    modelName = "NTP012_DCDC_Avg_v1";
    bdclose("all");

    if bdIsLoaded(modelName)
        close_system(modelName, 0);
    end

    if exist(modelName + ".slx", "file") == 2
        delete(modelName + ".slx");
    end

    new_system(modelName);
    if usejava("desktop")
        open_system(modelName);
    end

    % 全局参数统一来自 ntp012_init_params，避免骨架模型和可运行模型数值不一致。
    scriptDir = fileparts(mfilename("fullpath"));
    run(fullfile(scriptDir, "ntp012_init_params.m"));
    assignin("base", "ntp012_param", ntp012_param);

    % 顶层块位置
    posScenario = [80 120 260 240];
    posCtrl     = [340 90 560 270];
    posPlant    = [650 90 890 270];
    posMeas     = [980 90 1220 270];
    posScope    = [1280 120 1410 260];

    add_block("simulink/Ports & Subsystems/Subsystem", modelName + "/Scenario_Manager", "Position", posScenario);
    add_block("simulink/Ports & Subsystems/Subsystem", modelName + "/Ctrl_DCDC_Discrete", "Position", posCtrl);
    add_block("simulink/Ports & Subsystems/Subsystem", modelName + "/Plant_Boost_Avg", "Position", posPlant);
    add_block("simulink/Ports & Subsystems/Subsystem", modelName + "/Meas_ADC_Emu", "Position", posMeas);
    add_block("simulink/Sinks/Scope", modelName + "/Scope_Main", "Position", posScope);
    set_param(modelName + "/Scope_Main", "NumInputPorts", "5");

    % 顶层 Inport/Outport
    add_block("simulink/Sources/Constant", modelName + "/Const_StartCmd", "Value", "1", "Position", [80 300 150 330]);
    add_block("simulink/Sources/Constant", modelName + "/Const_StopCmd",  "Value", "0", "Position", [80 340 150 370]);

    add_block("simulink/Sinks/Out1", modelName + "/out_state", "Position", [1280 300 1310 320]);
    add_block("simulink/Sinks/Out1", modelName + "/out_error", "Position", [1280 340 1310 360]);
    add_block("simulink/Sinks/Out1", modelName + "/out_duty",  "Position", [1280 380 1310 400]);

    % 建立子系统端口（最小骨架）
    ensure_port(modelName + "/Scenario_Manager", "Out1", "Vin_cmd", 1);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "Rload_cmd", 2);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "TargetV_cmd", 3);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "TargetIlim_cmd", 4);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "Start_cmd", 5);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "SoftStop_cmd", 6);
    ensure_port(modelName + "/Scenario_Manager", "Out1", "HardStop_cmd", 7);

    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "Vin_meas", 1);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "Vout_meas", 2);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "Iin_meas", 3);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "Iout_meas", 4);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "TargetV_cmd", 5);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "TargetIlim_cmd", 6);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "Start_cmd", 7);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "SoftStop_cmd", 8);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "In1",  "HardStop_cmd", 9);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "Out1", "Duty_cmd", 1);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "Out1", "State_code", 2);
    ensure_port(modelName + "/Ctrl_DCDC_Discrete", "Out1", "Error_code", 3);

    ensure_port(modelName + "/Plant_Boost_Avg", "In1",  "Vin", 1);
    ensure_port(modelName + "/Plant_Boost_Avg", "In1",  "Duty", 2);
    ensure_port(modelName + "/Plant_Boost_Avg", "In1",  "Rload", 3);
    ensure_port(modelName + "/Plant_Boost_Avg", "Out1", "Vout", 1);
    ensure_port(modelName + "/Plant_Boost_Avg", "Out1", "Iin", 2);
    ensure_port(modelName + "/Plant_Boost_Avg", "Out1", "Iout", 3);

    ensure_port(modelName + "/Meas_ADC_Emu", "In1",  "Vin_phy", 1);
    ensure_port(modelName + "/Meas_ADC_Emu", "In1",  "Vout_phy", 2);
    ensure_port(modelName + "/Meas_ADC_Emu", "In1",  "Iin_phy", 3);
    ensure_port(modelName + "/Meas_ADC_Emu", "In1",  "Iout_phy", 4);
    ensure_port(modelName + "/Meas_ADC_Emu", "Out1", "Vin_meas", 1);
    ensure_port(modelName + "/Meas_ADC_Emu", "Out1", "Vout_meas", 2);
    ensure_port(modelName + "/Meas_ADC_Emu", "Out1", "Iin_meas", 3);
    ensure_port(modelName + "/Meas_ADC_Emu", "Out1", "Iout_meas", 4);

    % 顶层关键连线
    add_line(modelName, "Scenario_Manager/1", "Plant_Boost_Avg/1", "autorouting", "on");  % Vin
    add_line(modelName, "Scenario_Manager/2", "Plant_Boost_Avg/3", "autorouting", "on");  % Rload
    add_line(modelName, "Ctrl_DCDC_Discrete/1", "Plant_Boost_Avg/2", "autorouting", "on");% Duty

    add_line(modelName, "Scenario_Manager/1", "Meas_ADC_Emu/1", "autorouting", "on");     % Vin phy
    add_line(modelName, "Plant_Boost_Avg/1", "Meas_ADC_Emu/2", "autorouting", "on");       % Vout phy
    add_line(modelName, "Plant_Boost_Avg/2", "Meas_ADC_Emu/3", "autorouting", "on");       % Iin phy
    add_line(modelName, "Plant_Boost_Avg/3", "Meas_ADC_Emu/4", "autorouting", "on");       % Iout phy

    add_line(modelName, "Meas_ADC_Emu/1", "Ctrl_DCDC_Discrete/1", "autorouting", "on");
    add_line(modelName, "Meas_ADC_Emu/2", "Ctrl_DCDC_Discrete/2", "autorouting", "on");
    add_line(modelName, "Meas_ADC_Emu/3", "Ctrl_DCDC_Discrete/3", "autorouting", "on");
    add_line(modelName, "Meas_ADC_Emu/4", "Ctrl_DCDC_Discrete/4", "autorouting", "on");

    add_line(modelName, "Scenario_Manager/3", "Ctrl_DCDC_Discrete/5", "autorouting", "on");
    add_line(modelName, "Scenario_Manager/4", "Ctrl_DCDC_Discrete/6", "autorouting", "on");
    add_line(modelName, "Scenario_Manager/5", "Ctrl_DCDC_Discrete/7", "autorouting", "on");
    add_line(modelName, "Scenario_Manager/6", "Ctrl_DCDC_Discrete/8", "autorouting", "on");
    add_line(modelName, "Scenario_Manager/7", "Ctrl_DCDC_Discrete/9", "autorouting", "on");

    add_line(modelName, "Ctrl_DCDC_Discrete/2", "out_state/1", "autorouting", "on");
    add_line(modelName, "Ctrl_DCDC_Discrete/3", "out_error/1", "autorouting", "on");
    add_line(modelName, "Ctrl_DCDC_Discrete/1", "out_duty/1", "autorouting", "on");

    add_line(modelName, "Plant_Boost_Avg/1", "Scope_Main/1", "autorouting", "on");
    add_line(modelName, "Plant_Boost_Avg/2", "Scope_Main/2", "autorouting", "on");
    add_line(modelName, "Ctrl_DCDC_Discrete/1", "Scope_Main/3", "autorouting", "on");
    add_line(modelName, "Ctrl_DCDC_Discrete/2", "Scope_Main/4", "autorouting", "on");
    add_line(modelName, "Ctrl_DCDC_Discrete/3", "Scope_Main/5", "autorouting", "on");

    % 设置固定步长（先按控制中断节拍）
    set_param(modelName, "SolverType", "Fixed-step", "Solver", "FixedStepDiscrete", "FixedStep", "1e-4");

    save_system(modelName);
    close_system(modelName, 0);
    fprintf("Model created: %s.slx\n", modelName);
    fprintf("Base workspace param struct: ntp012_param\n");
    fprintf("Next: fill internal equations in Plant_Boost_Avg and Ctrl_DCDC_Discrete.\n");
end

function ensure_port(subsysPath, portType, portName, portNumber)
% ensure_port
% 作用：在指定子系统中创建并命名端口，避免重复创建时报错。

    portPath = subsysPath + "/" + portName;
    if exist_block(portPath)
        return;
    end

    if strcmp(portType, "In1")
        blockLib = "simulink/Ports & Subsystems/In1";
        posX = 30;
    else
        blockLib = "simulink/Ports & Subsystems/Out1";
        posX = 300;
    end

    posY = 40 + (portNumber - 1) * 35;
    add_block(blockLib, portPath, "Position", [posX posY posX + 30 posY + 14]);
    set_param(portPath, "Port", num2str(portNumber));
end

function tf = exist_block(blockPath)
% exist_block
% 作用：判断 Simulink 模块是否已存在。
    tf = false;
    try
        get_param(blockPath, "Handle");
        tf = true;
    catch
        tf = false;
    end
end
