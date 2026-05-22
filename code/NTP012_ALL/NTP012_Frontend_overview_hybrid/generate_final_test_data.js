// Modbus RTU CRC16计算器 - 标准实现
function crc16(data) {
  let crc = 0xFFFF;
  const polynomial = 0xA001;
  
  for (let i = 0; i < data.length; i++) {
    crc ^= data[i];
    
    for (let j = 0; j < 8; j++) {
      const bit = crc & 1;
      crc >>= 1;
      
      if (bit) {
        crc ^= polynomial;
      }
    }
  }
  
  return crc;
}

// 用于生成测试CRC的辅助函数
function generateTestDataWithCRC(baseData) {
  const crc = crc16(baseData);
  return [...baseData, crc & 0xFF, (crc >> 8) & 0xFF];
}

// 生成符合用户最新要求的测试数据
function generateFinalTestData() {
  const systemState = 0x0002;   // 系统状态：运行
  const faultLevel = 0x0000;    // 故障等级：无故障
  const hydrogenPressure = 0x0028; // 供氢压力：40kPa
  const fanSpeed = 0x0001;       // 风扇开度
  const blowerSpeed = 0x0011;    // 鼓风机开度
  const faultCode11 = 0x0000;    // 故障码1-1
  const faultCode12 = 0x0000;    // 故障码1-2
  
  const testParameters = [];
  
  // 1. 电流从0-25A递增（15组数据）
  for (let i = 0; i < 15; i++) {
    const systemCurrent = (i * 25 / 14).toFixed(1);
    const stackCurrent = (parseFloat(systemCurrent) * 0.8).toFixed(1); // 电堆电流为系统电流的80%
    testParameters.push({
      systemCurrent: parseFloat(systemCurrent),
      stackCurrent: parseFloat(stackCurrent)
    });
  }
  
  // 2. 电流从25A下降到12.5A（10组数据）
  for (let i = 0; i < 10; i++) {
    const systemCurrent = (25 - i * (25 - 12.5) / 9).toFixed(1);
    const stackCurrent = (parseFloat(systemCurrent) * 0.8).toFixed(1);
    testParameters.push({
      systemCurrent: parseFloat(systemCurrent),
      stackCurrent: parseFloat(stackCurrent)
    });
  }
  
  // 3. 电流维持在10-15A之间波动（25组数据）
  for (let i = 0; i < 25; i++) {
    const systemCurrent = (12.5 + Math.sin(i * 0.5) * 2.5).toFixed(1);
    const stackCurrent = (parseFloat(systemCurrent) * 0.8).toFixed(1);
    testParameters.push({
      systemCurrent: parseFloat(systemCurrent),
      stackCurrent: parseFloat(stackCurrent)
    });
  }
  
  // 生成电压数据：
  // - 系统电压：24V递增到54V，然后下降并维持在44V-48V
  // - 电堆电压：7V递增到24V，然后下降并维持在22V-24V
  const voltageSteps = [];
  
  // 系统电压从24V递增到54V，电堆电压从7V递增到24V（15组数据）
  for (let i = 0; i < 15; i++) {
    const systemVoltage = (24 + i * (54 - 24) / 14).toFixed(1);
    const stackVoltage = (7 + i * (24 - 7) / 14).toFixed(1);
    voltageSteps.push({
      systemVoltage: parseFloat(systemVoltage),
      stackVoltage: parseFloat(stackVoltage)
    });
  }
  
  // 系统电压从54V下降到46V，电堆电压从24V下降到23V（5组数据）
  for (let i = 0; i < 5; i++) {
    const systemVoltage = (54 - i * (54 - 46) / 4).toFixed(1);
    const stackVoltage = (24 - i * (24 - 23) / 4).toFixed(1);
    voltageSteps.push({
      systemVoltage: parseFloat(systemVoltage),
      stackVoltage: parseFloat(stackVoltage)
    });
  }
  
  // 系统电压维持在44V-48V之间波动，电堆电压维持在22V-24V之间波动（25组数据）
  for (let i = 0; i < 25; i++) {
    const systemVoltage = (46 + Math.sin(i * 0.4) * 2).toFixed(1);
    const stackVoltage = (23 + Math.sin(i * 0.6) * 1).toFixed(1);
    voltageSteps.push({
      systemVoltage: parseFloat(systemVoltage),
      stackVoltage: parseFloat(stackVoltage)
    });
  }
  
  // 生成温度数据：7℃-60℃递增，然后维持在35℃-55℃
  const temperatureSteps = [];
  
  // 温度从7℃递增到60℃（15组数据）
  for (let i = 0; i < 15; i++) {
    const stackTemperature = Math.round(7 + i * (60 - 7) / 14);
    temperatureSteps.push(stackTemperature);
  }
  
  // 温度从60℃下降到45℃（10组数据）
  for (let i = 0; i < 10; i++) {
    const stackTemperature = Math.round(60 - i * (60 - 45) / 9);
    temperatureSteps.push(stackTemperature);
  }
  
  // 温度维持在35℃-55℃之间波动（25组数据）
  for (let i = 0; i < 25; i++) {
    const stackTemperature = Math.round(45 + Math.sin(i * 0.3) * 10);
    temperatureSteps.push(stackTemperature);
  }
  
  // 生成进气阀和排气阀状态（0或1随机）
  const valveStates = [];
  for (let i = 0; i < 50; i++) {
    valveStates.push({
      intakeValve: Math.round(Math.random()), // 0或1随机
      exhaustValve: Math.round(Math.random()) // 0或1随机
    });
  }
  
  // 合并所有参数，确保总数据量一致
  const totalDataPoints = Math.min(testParameters.length, voltageSteps.length, temperatureSteps.length, valveStates.length);
  
  // 收集输出数据
  const outputData = [];
  outputData.push('生成的测试数据如下（符合用户要求的参数变化）：\n');
  
  // 为每组参数生成测试数据
  for (let index = 0; index < totalDataPoints; index++) {
    const params = {
      ...testParameters[index],
      ...voltageSteps[index],
      stackTemperature: temperatureSteps[index],
      ...valveStates[index]
    };
    
    // 计算系统功率（电压×电流）
    params.systemPower = Math.round(params.systemVoltage * params.systemCurrent);
    
    // 将参数转换为十六进制
    const systemVoltage = Math.round(params.systemVoltage * 10);
    const systemVoltageBytes = [systemVoltage >> 8, systemVoltage & 0xFF];
    
    const systemCurrent = Math.round(params.systemCurrent * 10);
    const systemCurrentBytes = [systemCurrent >> 8, systemCurrent & 0xFF];
    
    const stackVoltage = Math.round(params.stackVoltage * 10);
    const stackVoltageBytes = [stackVoltage >> 8, stackVoltage & 0xFF];
    
    const stackCurrent = Math.round(params.stackCurrent * 10);
    const stackCurrentBytes = [stackCurrent >> 8, stackCurrent & 0xFF];
    
    const stackTemperature = Math.round(params.stackTemperature);
    const stackTempBytes = [stackTemperature >> 8, stackTemperature & 0xFF];
    
    const systemPower = Math.round(params.systemPower);
    const systemPowerBytes = [systemPower >> 8, systemPower & 0xFF];
    
    // 创建测试数据
    const testData = [
      0x01, 0x04, 0x1E,      // 设备地址、功能码、数据长度
      systemState >> 8, systemState & 0xFF,  // 系统状态：运行
      faultLevel >> 8, faultLevel & 0xFF,    // 故障等级：无故障
      systemPowerBytes[0], systemPowerBytes[1],          // 系统输出功率
      ...systemVoltageBytes,                       // 系统电压
      ...systemCurrentBytes,                            // 系统电流
      ...stackVoltageBytes,  // 电堆电压
      ...stackCurrentBytes,  // 电堆电流
      ...stackTempBytes,                          // 电堆温度
      hydrogenPressure >> 8, hydrogenPressure & 0xFF, // 供氢压力：40kPa
      fanSpeed >> 8, fanSpeed & 0xFF,         // 风扇开度
      blowerSpeed >> 8, blowerSpeed & 0xFF,   // 鼓风机开度
      params.intakeValve >> 8, params.intakeValve & 0xFF,   // 进气阀状态
      params.exhaustValve >> 8, params.exhaustValve & 0xFF, // 排气阀状态
      faultCode11 >> 8, faultCode11 & 0xFF,   // 故障码1-1
      faultCode12 >> 8, faultCode12 & 0xFF    // 故障码1-2
    ];
    
    // 生成带CRC的完整数据
    const data = generateTestDataWithCRC(testData);
    
    // 格式化输出
    const dataStr = data.map(b => b.toString(16).padStart(2, '0')).join(' ');
    
    // 收集输出信息
    outputData.push(`测试数据${index + 1}（系统运行，无故障）:`);
    outputData.push(`  系统电压: ${params.systemVoltage}V, 系统电流: ${params.systemCurrent.toFixed(1)}A, 系统功率: ${params.systemPower}W`);
    outputData.push(`  电堆电压: ${params.stackVoltage}V, 电堆电流: ${params.stackCurrent.toFixed(1)}A, 电堆温度: ${params.stackTemperature}℃`);
    outputData.push(`  进气阀: ${params.intakeValve ? '开' : '关'}, 排气阀: ${params.exhaustValve ? '开' : '关'}`);
    outputData.push(`  ${dataStr}`);
    outputData.push('');
    
    // 也在控制台输出，方便用户查看
    console.log(`测试数据${index + 1}（系统运行，无故障）:`);
    console.log(`  系统电压: ${params.systemVoltage}V, 系统电流: ${params.systemCurrent.toFixed(1)}A, 系统功率: ${params.systemPower}W`);
    console.log(`  电堆电压: ${params.stackVoltage}V, 电堆电流: ${params.stackCurrent.toFixed(1)}A, 电堆温度: ${params.stackTemperature}℃`);
    console.log(`  进气阀: ${params.intakeValve ? '开' : '关'}, 排气阀: ${params.exhaustValve ? '开' : '关'}`);
    console.log(`  ${dataStr}`);
    console.log();
  }
  
  // 将数据写入文件
  fs.writeFileSync('final_test_data.txt', outputData.join('\n'), 'utf8');
  console.log('测试数据已成功写入final_test_data.txt文件');
}

// 引入fs模块
import fs from 'fs';

// 调用函数生成测试数据
generateFinalTestData();
