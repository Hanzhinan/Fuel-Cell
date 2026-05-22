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

// 生成包含电压、温度、功率、电流等多参数变化的测试数据
function generateMultiParameterTestData() {
  const systemState = 0x0002;   // 系统状态：运行
  const faultLevel = 0x0000;    // 故障等级：无故障
  const hydrogenPressure = 0x0028; // 供氢压力：40kPa
  const fanSpeed = 0x0001;       // 风扇开度
  const blowerSpeed = 0x0011;    // 鼓风机开度
  const intakeValve = 0x0001;    // 进气阀状态
  const exhaustValve = 0x0000;   // 排气阀状态
  const faultCode11 = 0x0000;    // 故障码1-1
  const faultCode12 = 0x0000;    // 故障码1-2
  
  // 定义要生成的多组测试参数（电压、电流、温度、功率）- 符合用户要求：电压0-48V，功率0-800W，温度0-60℃
  const testParameters = [
    { systemVoltage: 12, systemCurrent: 10, stackVoltage: 24, stackCurrent: 5, stackTemperature: 25, systemPower: 120 },  // 低电压低功率场景
    { systemVoltage: 24, systemCurrent: 16.7, stackVoltage: 36, stackCurrent: 10, stackTemperature: 35, systemPower: 400 },  // 中电压中功率场景
    { systemVoltage: 36, systemCurrent: 11.1, stackVoltage: 42, stackCurrent: 15, stackTemperature: 45, systemPower: 400 },  // 高电压中功率场景
    { systemVoltage: 48, systemCurrent: 16.7, stackVoltage: 48, stackCurrent: 20, stackTemperature: 60, systemPower: 800 },  // 最高电压最高功率场景
    { systemVoltage: 8, systemCurrent: 12.5, stackVoltage: 16, stackCurrent: 6, stackTemperature: 15, systemPower: 100 },  // 低电压低功率场景
    { systemVoltage: 20, systemCurrent: 20, stackVoltage: 30, stackCurrent: 13, stackTemperature: 50, systemPower: 400 },  // 中电压中功率场景
    { systemVoltage: 32, systemCurrent: 18.75, stackVoltage: 40, stackCurrent: 15, stackTemperature: 55, systemPower: 600 },  // 高电压高功率场景
    { systemVoltage: 40, systemCurrent: 20, stackVoltage: 45, stackCurrent: 17, stackTemperature: 60, systemPower: 800 },  // 高电压最高功率场景
    { systemVoltage: 5, systemCurrent: 8, stackVoltage: 10, stackCurrent: 4, stackTemperature: 10, systemPower: 40 },  // 极低电压极低功率场景
    { systemVoltage: 15, systemCurrent: 26.7, stackVoltage: 25, stackCurrent: 16, stackTemperature: 40, systemPower: 400 },  // 中电压中功率场景
  ];
  
  console.log('生成的测试数据如下（电压、温度、功率变化）：\n');
  
  // 为每组参数生成测试数据
  testParameters.forEach((params, index) => {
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
      intakeValve >> 8, intakeValve & 0xFF,   // 进气阀状态
      exhaustValve >> 8, exhaustValve & 0xFF, // 排气阀状态
      faultCode11 >> 8, faultCode11 & 0xFF,   // 故障码1-1
      faultCode12 >> 8, faultCode12 & 0xFF    // 故障码1-2
    ];
    
    // 生成带CRC的完整数据
    const data = generateTestDataWithCRC(testData);
    
    // 输出结果
    console.log(`测试数据${index + 1}（系统运行，无故障）:`);
    console.log(`  系统电压: ${params.systemVoltage}V, 系统电流: ${params.systemCurrent.toFixed(1)}A, 系统功率: ${params.systemPower}W`);
    console.log(`  电堆电压: ${params.stackVoltage}V, 电堆电流: ${params.stackCurrent.toFixed(1)}A, 电堆温度: ${params.stackTemperature}℃`);
    console.log(`  ${data.map(b => b.toString(16).padStart(2, '0')).join(' ')}`);
    console.log();
  });
}

// 调用函数生成测试数据
generateMultiParameterTestData();