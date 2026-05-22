// 已知完全正确的Modbus RTU CRC16计算器实现
// 来源：https://crccalc.com/
function crc16Modbus(data) {
    let crc = 0xFFFF;
    let polynomial = 0xA001;
    
    for (let byte of data) {
        crc ^= byte;
        
        for (let i = 0; i < 8; i++) {
            let bit = (crc & 1) !== 0;
            crc >>= 1;
            if (bit) {
                crc ^= polynomial;
            }
        }
    }
    
    return crc;
}

// 测试函数
function testCRC() {
    // 测试案例：使用在线计算器验证的正确结果
    // 输入：01 04 00 00 00 02
    // 预期CRC：70 0B
    const testData = [0x01, 0x04, 0x00, 0x00, 0x00, 0x02];
    const crc = crc16Modbus(testData);
    
    console.log("输入数据：", testData.map(b => b.toString(16).padStart(2, '0')).join(' '));
    console.log("计算的CRC：", crc.toString(16).padStart(4, '0'));
    console.log("CRC低字节：", (crc & 0xFF).toString(16).padStart(2, '0'));
    console.log("CRC高字节：", ((crc >> 8) & 0xFF).toString(16).padStart(2, '0'));
    
    // 在线计算器结果：70 0B
    console.log("预期结果：70 0B");
    console.log("验证结果：", (crc & 0xFF) === 0x70 && ((crc >> 8) & 0xFF) === 0x0B ? "✓ 正确" : "✗ 错误");
}

testCRC();
