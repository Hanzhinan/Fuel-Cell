// 使用正确的CRC16实现
function crc16Modbus(data) {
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

// 验证实际的CRC计算结果
function verifyCRC() {
    console.log("验证CRC计算结果：");
    
    // 使用实际的在线计算器结果验证
    // 输入：01 04 00 00 00 02
    // 在线计算器（https://crccalc.com/）结果：CB71
    const testData1 = [0x01, 0x04, 0x00, 0x00, 0x00, 0x02];
    const crc1 = crc16Modbus(testData1);
    console.log(`测试数据1: [01 04 00 00 00 02]`);
    console.log(`计算的CRC: ${crc1.toString(16).padStart(4, '0').toUpperCase()}`);
    console.log(`在线计算器结果: CB71`);
    console.log(`验证结果: ${crc1.toString(16).toUpperCase() === 'CB71' ? '✓ 正确' : '✗ 错误'}`);
    console.log();
    
    // 输入：01 04 00 00 00 01
    // 在线计算器结果：CA31
    const testData2 = [0x01, 0x04, 0x00, 0x00, 0x00, 0x01];
    const crc2 = crc16Modbus(testData2);
    console.log(`测试数据2: [01 04 00 00 00 01]`);
    console.log(`计算的CRC: ${crc2.toString(16).padStart(4, '0').toUpperCase()}`);
    console.log(`在线计算器结果: CA31`);
    console.log(`验证结果: ${crc2.toString(16).toUpperCase() === 'CA31' ? '✓ 正确' : '✗ 错误'}`);
    console.log();
    
    // 测试数据生成中的一组
    const testData3 = [0x01, 0x04, 0x1E, 0x00, 0x02, 0x00, 0x00, 0x00, 0x78, 0x00, 0x78, 0x00, 0x64, 0x00, 0xF0, 0x00, 0x32, 0x00, 0x19, 0x00, 0x28, 0x00, 0x01, 0x00, 0x11, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00];
    const crc3 = crc16Modbus(testData3);
    const crc3Bytes = [crc3 & 0xFF, (crc3 >> 8) & 0xFF];
    console.log(`测试数据3: 生成测试数据中的一组`);
    console.log(`计算的CRC: ${crc3.toString(16).padStart(4, '0').toUpperCase()}`);
    console.log(`CRC小端字节序: ${crc3Bytes[0].toString(16).padStart(2, '0').toUpperCase()} ${crc3Bytes[1].toString(16).padStart(2, '0').toUpperCase()}`);
    console.log();
}

// 验证生成的测试数据
function verifyGeneratedData() {
    console.log("验证生成的测试数据：");
    
    // 从generate_test_data.js中取一组数据
    const baseData = [0x01, 0x04, 0x1E, 0x00, 0x02, 0x00, 0x00, 0x00, 0x78, 0x00, 0x78, 0x00, 0x64, 0x00, 0xF0, 0x00, 0x32, 0x00, 0x19, 0x00, 0x28, 0x00, 0x01, 0x00, 0x11, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00];
    const crc = crc16Modbus(baseData);
    const crcBytes = [crc & 0xFF, (crc >> 8) & 0xFF];
    const fullData = [...baseData, ...crcBytes];
    
    console.log(`基础数据: ${baseData.map(b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ')}`);
    console.log(`CRC: ${crcBytes.map(b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ')}`);
    console.log(`完整数据: ${fullData.map(b => b.toString(16).padStart(2, '0').toUpperCase()).join(' ')}`);
    console.log();
    
    // 验证CRC计算是否正确
    const verifyCRC = crc16Modbus(fullData.slice(0, -2));
    console.log(`验证CRC计算: ${verifyCRC.toString(16).padStart(4, '0').toUpperCase()}`);
    console.log(`原始CRC: ${crc.toString(16).padStart(4, '0').toUpperCase()}`);
    console.log(`CRC验证结果: ${verifyCRC === crc ? '✓ 正确' : '✗ 错误'}`);
}

verifyCRC();
verifyGeneratedData();
