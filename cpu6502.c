#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// ==========================================
// 1. 核心状态定义
// ==========================================
typedef struct {
    uint8_t a, x, y;
    uint8_t sp;
    uint16_t pc;
    uint8_t status;
    uint64_t cycles;
    int halted;
    uint8_t memory[65536];
} CPU6502;

#define FLAG_C 0x01
#define FLAG_Z 0x02
#define FLAG_I 0x04
#define FLAG_D 0x08
#define FLAG_U 0x10
#define FLAG_B 0x20
#define FLAG_V 0x40
#define FLAG_N 0x80

uint8_t read_bus(CPU6502 *cpu, uint16_t addr) { return cpu->memory[addr]; }
void write_bus(CPU6502 *cpu, uint16_t addr, uint8_t data) { cpu->memory[addr] = data; }

#define SET_FLAG(f) (cpu->status |= (f))
#define CLEAR_FLAG(f) (cpu->status &= ~(f))
#define GET_FLAG(f) (cpu->status & (f))

#define UPDATE_NZ(val) \
    do { \
        if ((val) == 0) SET_FLAG(FLAG_Z); else CLEAR_FLAG(FLAG_Z); \
        if ((val) & 0x80) SET_FLAG(FLAG_N); else CLEAR_FLAG(FLAG_N); \
    } while (0)

uint16_t read_word(CPU6502 *cpu, uint16_t addr) {
    return read_bus(cpu, addr) | (read_bus(cpu, (uint16_t)(addr + 1)) << 8);
}

#define PUSH8(val) (write_bus(cpu, (uint16_t)(0x0100 + cpu->sp--), (val)))
#define PUSH16(val) (PUSH8((val) >> 8), PUSH8((val) & 0xFF))
#define POP8() (read_bus(cpu, (uint16_t)(0x0100 + ++cpu->sp)))
#define POP16() (POP8() | (POP8() << 8))

// ==========================================
// 2. 寻址模式
// ==========================================
uint16_t am_imm(CPU6502 *cpu) { return cpu->pc++; }
uint16_t am_abs(CPU6502 *cpu) { uint16_t addr = read_word(cpu, cpu->pc); cpu->pc += 2; return addr; }
uint16_t am_absx(CPU6502 *cpu) { uint16_t addr = (uint16_t)(read_word(cpu, cpu->pc) + cpu->x); cpu->pc += 2; return addr; }
uint16_t am_absy(CPU6502 *cpu) { uint16_t addr = (uint16_t)(read_word(cpu, cpu->pc) + cpu->y); cpu->pc += 2; return addr; }
uint16_t am_zp(CPU6502 *cpu)  { return read_bus(cpu, cpu->pc++); }
uint16_t am_zpx(CPU6502 *cpu){ return (uint8_t)(read_bus(cpu, cpu->pc++) + cpu->x); }

void am_rel(CPU6502 *cpu, uint8_t condition) {
    int8_t offset = (int8_t)read_bus(cpu, cpu->pc++);
    if (condition) {
        cpu->pc = (uint16_t)(cpu->pc + offset);
        cpu->cycles += 3;
    } else {
        cpu->cycles += 2;
    }
}

// ==========================================
// 3. 运算宏
// ==========================================
#define ADC(cpu, val) \
    do { \
        uint8_t m = (val); \
        uint16_t sum16 = cpu->a + m + (GET_FLAG(FLAG_C) ? 1 : 0); \
        uint8_t sum8 = (uint8_t)sum16; \
        if (sum16 > 0xFF) SET_FLAG(FLAG_C); else CLEAR_FLAG(FLAG_C); \
        if (((cpu->a ^ sum8) & 0x80) && ((cpu->a ^ m) & 0x80) == 0) SET_FLAG(FLAG_V); else CLEAR_FLAG(FLAG_V); \
        cpu->a = sum8; \
        UPDATE_NZ(cpu->a); \
    } while (0)

#define SBC(cpu, val) ADC(cpu, (uint8_t)~(val))

#define CMP(cpu, reg, val) \
    do { \
        uint8_t m = (val); \
        if ((reg) >= m) SET_FLAG(FLAG_C); else CLEAR_FLAG(FLAG_C); \
        UPDATE_NZ((uint8_t)((reg) - m)); \
    } while (0)

// ==========================================
// 4. 简化版指令
// ==========================================
void op_NOP(CPU6502 *cpu) { cpu->cycles += 2; }
void op_BRK(CPU6502 *cpu) { cpu->halted = 1; cpu->cycles += 7; }
void op_LDA(CPU6502 *cpu, uint16_t addr) { cpu->a = read_bus(cpu, addr); UPDATE_NZ(cpu->a); cpu->cycles += 4; }
void op_STA(CPU6502 *cpu, uint16_t addr) { write_bus(cpu, addr, cpu->a); cpu->cycles += 4; }
void op_JMP_abs(CPU6502 *cpu) { cpu->pc = am_abs(cpu); cpu->cycles += 3; }

// ==========================================
// 5. 指令分发
// ==========================================
void execute(CPU6502 *cpu) {
    uint8_t opcode = read_bus(cpu, cpu->pc++);
    switch (opcode) {
        // 基础与控制
        case 0xEA: op_NOP(cpu); break;
        case 0x00: op_BRK(cpu); break;
        case 0x4C: op_JMP_abs(cpu); break;
        case 0x60: cpu->pc = POP16(); cpu->cycles += 6; break;              // RTS
        case 0x40: cpu->status = POP8(); cpu->cycles += 6; break;           // RTI

        // 寄存器传输
        case 0xAA: cpu->x = cpu->a; UPDATE_NZ(cpu->x); cpu->cycles += 2; break;  // TAX
        case 0xA8: cpu->y = cpu->a; UPDATE_NZ(cpu->y); cpu->cycles += 2; break;  // TAY
        case 0x8A: cpu->a = cpu->x; UPDATE_NZ(cpu->a); cpu->cycles += 2; break;  // TXA
        case 0x98: cpu->a = cpu->y; UPDATE_NZ(cpu->a); cpu->cycles += 2; break;  // TYA
        case 0xA2: cpu->x = read_bus(cpu, am_imm(cpu)); UPDATE_NZ(cpu->x); cpu->cycles += 2; break; // LDX imm
        case 0xA0: cpu->y = read_bus(cpu, am_imm(cpu)); UPDATE_NZ(cpu->y); cpu->cycles += 2; break; // LDY imm

        // 标志位
        case 0x18: CLEAR_FLAG(FLAG_C); cpu->cycles += 2; break;  // CLC
        case 0x38: SET_FLAG(FLAG_C);   cpu->cycles += 2; break;  // SEC
        case 0x58: CLEAR_FLAG(FLAG_I); cpu->cycles += 2; break;  // CLI
        case 0x78: SET_FLAG(FLAG_I);   cpu->cycles += 2; break;  // SEI
        case 0xD8: CLEAR_FLAG(FLAG_D); cpu->cycles += 2; break;  // CLD
        case 0xF8: SET_FLAG(FLAG_D);   cpu->cycles += 2; break;  // SED

        // 加载 / 存储
        case 0xA9: op_LDA(cpu, am_imm(cpu)); break;
        case 0xAD: op_LDA(cpu, am_abs(cpu)); break;
        case 0xBD: op_LDA(cpu, am_absx(cpu)); break;
        case 0xB9: op_LDA(cpu, am_absy(cpu)); break;
        case 0xA5: op_LDA(cpu, am_zp(cpu)); break;
        case 0xB5: op_LDA(cpu, am_zpx(cpu)); break;
        case 0x8D: op_STA(cpu, am_abs(cpu)); break;
        case 0x85: op_STA(cpu, am_zp(cpu)); break;

        // 算术 / 逻辑
        case 0x69: ADC(cpu, read_bus(cpu, am_imm(cpu))); cpu->cycles += 2; break;
        case 0xE9: SBC(cpu, read_bus(cpu, am_imm(cpu))); cpu->cycles += 2; break;
        case 0x29: cpu->a &= read_bus(cpu, am_imm(cpu)); UPDATE_NZ(cpu->a); cpu->cycles += 2; break; // AND imm
        case 0x09: cpu->a |= read_bus(cpu, am_imm(cpu)); UPDATE_NZ(cpu->a); cpu->cycles += 2; break; // ORA imm
        case 0x49: cpu->a ^= read_bus(cpu, am_imm(cpu)); UPDATE_NZ(cpu->a); cpu->cycles += 2; break; // EOR imm
        case 0xC9: CMP(cpu, cpu->a, read_bus(cpu, am_imm(cpu))); cpu->cycles += 2; break;            // CMP imm
        case 0xE0: CMP(cpu, cpu->x, read_bus(cpu, am_imm(cpu))); cpu->cycles += 2; break;            // CPX imm
        case 0xC0: CMP(cpu, cpu->y, read_bus(cpu, am_imm(cpu))); cpu->cycles += 2; break;            // CPY imm

        // 自增 / 自减
        case 0xE8: cpu->x = (uint8_t)(cpu->x + 1); UPDATE_NZ(cpu->x); cpu->cycles += 2; break;  // INX
        case 0xC8: cpu->y = (uint8_t)(cpu->y + 1); UPDATE_NZ(cpu->y); cpu->cycles += 2; break;  // INY
        case 0xCA: cpu->x = (uint8_t)(cpu->x - 1); UPDATE_NZ(cpu->x); cpu->cycles += 2; break;  // DEX
        case 0x88: cpu->y = (uint8_t)(cpu->y - 1); UPDATE_NZ(cpu->y); cpu->cycles += 2; break;  // DEY

        // 分支
        case 0xF0: am_rel(cpu, GET_FLAG(FLAG_Z)); break;               // BEQ
        case 0xD0: am_rel(cpu, !GET_FLAG(FLAG_Z)); break;              // BNE
        case 0x90: am_rel(cpu, !GET_FLAG(FLAG_C)); break;              // BCC
        case 0xB0: am_rel(cpu, GET_FLAG(FLAG_C)); break;               // BCS
        case 0x50: am_rel(cpu, !GET_FLAG(FLAG_V)); break;              // BVC
        case 0x70: am_rel(cpu, GET_FLAG(FLAG_V)); break;               // BVS
        case 0x10: am_rel(cpu, !GET_FLAG(FLAG_N)); break;              // BPL
        case 0x30: am_rel(cpu, GET_FLAG(FLAG_N)); break;               // BMI

        // 栈
        case 0x48: PUSH8(cpu->a); cpu->cycles += 3; break;             // PHA
        case 0x68: cpu->a = POP8(); UPDATE_NZ(cpu->a); cpu->cycles += 4; break;  // PLA

        default:
            printf("警告: 未实现指令 0x%02X at 0x%04X\n", opcode, cpu->pc - 1);
            cpu->halted = 1;
            break;
    }
}

// ==========================================
// 6. ROM 加载器
// ==========================================
int load_rom(CPU6502 *cpu, const char *filename) {
    FILE *file = fopen(filename, "rb");
    if (!file) {
        printf("错误: 找不到文件 %s\n", filename);
        return 0;
    }

    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (size <= 0 || size > 0x8000) {
        printf("错误: 文件大小非法 (%ld bytes)。最大支持 32KB (0x8000)\n", size);
        fclose(file);
        return 0;
    }

    size_t bytes_read = fread(&cpu->memory[0x8000], 1, size, file);
    fclose(file);

    printf("成功加载 ROM: %s (%zu bytes)\n", filename, bytes_read);
    return 1;
}

// ==========================================
// 7. 主函数
// ==========================================
int main(int argc, char *argv[]) {
    SetConsoleOutputCP(CP_UTF8);

    CPU6502 cpu;
    memset(&cpu, 0, sizeof(cpu));
    cpu.sp = 0xFD;
    cpu.status = FLAG_U | FLAG_I;

    if (argc < 2) {
        printf("用法: %s <rom文件.bin>\n", argv[0]);
        return 1;
    }

    if (!load_rom(&cpu, argv[1])) return 1;

    // 从复位向量 $FFFC 取入口地址（你的 link.cfg 已经写好了真向量）
    cpu.pc = read_word(&cpu, 0xFFFC);
    printf("入口地址: $%04X\n", cpu.pc);
    printf("开始执行...\n");

    uint64_t max_cycles = 100000000ULL;   // 死循环保护
    while (!cpu.halted && cpu.cycles < max_cycles) {
        execute(&cpu);
    }

    if (cpu.cycles >= max_cycles) {
        printf("已达到周期上限，判定为死循环停机。PC=$%04X\n", cpu.pc);
    }

    printf("执行完毕。周期: %llu\n", (unsigned long long)cpu.cycles);
    printf("A=$%02X  X=$%02X  Y=$%02X  P=%02X\n", cpu.a, cpu.x, cpu.y, cpu.status);
    return 0;
}