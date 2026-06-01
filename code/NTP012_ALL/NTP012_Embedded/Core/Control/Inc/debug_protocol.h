#ifndef DEBUG_PROTOCOL_H
#define DEBUG_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define DEBUG_PROTOCOL_CMD_DIAGNOSTIC 0x30U /* 485 调试命令：读取诊断快照 */
#define DEBUG_PROTOCOL_PAYLOAD_VERSION 0x01U /* 调试载荷版本号 */
#define DEBUG_PROTOCOL_DIAGNOSTIC_PAYLOAD_LEN 33U /* 诊断快照载荷长度；已删除氢瓶压力保留字段。 */

uint8_t DebugBuildDiagnosticPayload(uint8_t *buffer, uint8_t bufferSize); /* 打包网页上位机诊断载荷 */

#ifdef __cplusplus
}
#endif

#endif /* DEBUG_PROTOCOL_H */
