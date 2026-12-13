/* GENERATED from opcodes.json - Xphasorh 0.1.0 encodings (CUSTOM-0, R-type, funct7 = 0000011) */
#ifndef XPHASORH_OPCODES_H
#define XPHASORH_OPCODES_H
#define XPHH_OPCODE_CUSTOM0 0x0Bu
#define XPHH_FUNCT7         0x03u
#define XPHH_FUNCT3_PUSH    0x0u
#define XPHH_FUNCT3_TICK    0x1u
#define XPHH_FUNCT3_RD      0x2u
#define XPHH_FUNCT3_SYNC    0x3u
/* instruction word for rd, rs1, rs2 */
#define XPHH_INSN(f3, rd, rs1, rs2) \
  ((XPHH_FUNCT7 << 25) | ((rs2) << 20) | ((rs1) << 15) | ((f3) << 12) | ((rd) << 7) | XPHH_OPCODE_CUSTOM0)
#endif
