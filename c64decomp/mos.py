"""6502/6510: Befehlstabelle und Erzeugung von C-Code.

Interpreter und uebersetzter Code entstehen aus derselben Beschreibung und machen in jedem Takt
denselben Buszugriff. Beide Wege sind deshalb taktgenau gleich und lassen sich gegeneinander pruefen.

Makros in der Laufzeit: T() Takt ohne ausgewerteten Lesezugriff, TA(a) dasselbe mit Adresse, RD/WR Lesen und Schreiben (je ein Takt),
F() naechstes Programmbyte, V(a) Programmbyte, das sich zur Laufzeit aendert.
"""
from __future__ import annotations

_ROWS = """
00 BRK imp|01 ORA inx|02 JAM imp|03 SLO inx|04 NOP zp|05 ORA zp|06 ASL zp|07 SLO zp|08 PHP imp|09 ORA imm|0a ASL acc|0b ANC imm|0c NOP abs|0d ORA abs|0e ASL abs|0f SLO abs
10 BPL rel|11 ORA iny|12 JAM imp|13 SLO iny|14 NOP zpx|15 ORA zpx|16 ASL zpx|17 SLO zpx|18 CLC imp|19 ORA aby|1a NOP imp|1b SLO aby|1c NOP abx|1d ORA abx|1e ASL abx|1f SLO abx
20 JSR abs|21 AND inx|22 JAM imp|23 RLA inx|24 BIT zp|25 AND zp|26 ROL zp|27 RLA zp|28 PLP imp|29 AND imm|2a ROL acc|2b ANC imm|2c BIT abs|2d AND abs|2e ROL abs|2f RLA abs
30 BMI rel|31 AND iny|32 JAM imp|33 RLA iny|34 NOP zpx|35 AND zpx|36 ROL zpx|37 RLA zpx|38 SEC imp|39 AND aby|3a NOP imp|3b RLA aby|3c NOP abx|3d AND abx|3e ROL abx|3f RLA abx
40 RTI imp|41 EOR inx|42 JAM imp|43 SRE inx|44 NOP zp|45 EOR zp|46 LSR zp|47 SRE zp|48 PHA imp|49 EOR imm|4a LSR acc|4b ALR imm|4c JMP abs|4d EOR abs|4e LSR abs|4f SRE abs
50 BVC rel|51 EOR iny|52 JAM imp|53 SRE iny|54 NOP zpx|55 EOR zpx|56 LSR zpx|57 SRE zpx|58 CLI imp|59 EOR aby|5a NOP imp|5b SRE aby|5c NOP abx|5d EOR abx|5e LSR abx|5f SRE abx
60 RTS imp|61 ADC inx|62 JAM imp|63 RRA inx|64 NOP zp|65 ADC zp|66 ROR zp|67 RRA zp|68 PLA imp|69 ADC imm|6a ROR acc|6b ARR imm|6c JMP ind|6d ADC abs|6e ROR abs|6f RRA abs
70 BVS rel|71 ADC iny|72 JAM imp|73 RRA iny|74 NOP zpx|75 ADC zpx|76 ROR zpx|77 RRA zpx|78 SEI imp|79 ADC aby|7a NOP imp|7b RRA aby|7c NOP abx|7d ADC abx|7e ROR abx|7f RRA abx
80 NOP imm|81 STA inx|82 NOP imm|83 SAX inx|84 STY zp|85 STA zp|86 STX zp|87 SAX zp|88 DEY imp|89 NOP imm|8a TXA imp|8b ANE imm|8c STY abs|8d STA abs|8e STX abs|8f SAX abs
90 BCC rel|91 STA iny|92 JAM imp|93 SHA iny|94 STY zpx|95 STA zpx|96 STX zpy|97 SAX zpy|98 TYA imp|99 STA aby|9a TXS imp|9b TAS aby|9c SHY abx|9d STA abx|9e SHX aby|9f SHA aby
a0 LDY imm|a1 LDA inx|a2 LDX imm|a3 LAX inx|a4 LDY zp|a5 LDA zp|a6 LDX zp|a7 LAX zp|a8 TAY imp|a9 LDA imm|aa TAX imp|ab LXA imm|ac LDY abs|ad LDA abs|ae LDX abs|af LAX abs
b0 BCS rel|b1 LDA iny|b2 JAM imp|b3 LAX iny|b4 LDY zpx|b5 LDA zpx|b6 LDX zpy|b7 LAX zpy|b8 CLV imp|b9 LDA aby|ba TSX imp|bb LAS aby|bc LDY abx|bd LDA abx|be LDX aby|bf LAX aby
c0 CPY imm|c1 CMP inx|c2 NOP imm|c3 DCP inx|c4 CPY zp|c5 CMP zp|c6 DEC zp|c7 DCP zp|c8 INY imp|c9 CMP imm|ca DEX imp|cb SBX imm|cc CPY abs|cd CMP abs|ce DEC abs|cf DCP abs
d0 BNE rel|d1 CMP iny|d2 JAM imp|d3 DCP iny|d4 NOP zpx|d5 CMP zpx|d6 DEC zpx|d7 DCP zpx|d8 CLD imp|d9 CMP aby|da NOP imp|db DCP aby|dc NOP abx|dd CMP abx|de DEC abx|df DCP abx
e0 CPX imm|e1 SBC inx|e2 NOP imm|e3 ISC inx|e4 CPX zp|e5 SBC zp|e6 INC zp|e7 ISC zp|e8 INX imp|e9 SBC imm|ea NOP imp|eb SBC imm|ec CPX abs|ed SBC abs|ee INC abs|ef ISC abs
f0 BEQ rel|f1 SBC iny|f2 JAM imp|f3 ISC iny|f4 NOP zpx|f5 SBC zpx|f6 INC zpx|f7 ISC zpx|f8 SED imp|f9 SBC aby|fa NOP imp|fb ISC aby|fc NOP abx|fd SBC abx|fe INC abx|ff ISC abx
"""
OPS: list[tuple[str, str]] = [("", "")] * 256
for _cell in _ROWS.replace("\n", "|").split("|"):
    if _cell:
        _c, _m, _a = _cell.split()
        OPS[int(_c, 16)] = (_m, _a)

SIZE = {"imp": 1, "acc": 1, "imm": 2, "zp": 2, "zpx": 2, "zpy": 2, "inx": 2, "iny": 2, "rel": 2, "abs": 3, "abx": 3, "aby": 3, "ind": 3}
LENGTH = [SIZE[m] for _, m in OPS]
LEGAL = [True] * 256
for _i, (_m, _a) in enumerate(OPS):
    LEGAL[_i] = _m not in ("SLO", "RLA", "SRE", "RRA", "SAX", "LAX", "DCP", "ISC", "ANC", "ALR", "ARR", "SBX", "ANE", "LXA", "LAS", "TAS",
                           "SHA", "SHX", "SHY", "JAM") and not (_m == "NOP" and _i != 0xEA) and _i != 0xEB

READ = {
    "LDA": "c->a = v; NZ(v);", "LDX": "c->x = v; NZ(v);", "LDY": "c->y = v; NZ(v);", "LAX": "c->a = c->x = v; NZ(v);",
    "ORA": "c->a |= v; NZ(c->a);", "AND": "c->a &= v; NZ(c->a);", "EOR": "c->a ^= v; NZ(c->a);",
    "ADC": "adc(c, v);", "SBC": "sbc(c, v);", "CMP": "CP(c->a, v);", "CPX": "CP(c->x, v);", "CPY": "CP(c->y, v);",
    "BIT": "c->n = v & 0x80; c->v = v >> 6 & 1; c->z = !(c->a & v);", "NOP": "",
    "ANC": "c->a &= v; NZ(c->a); c->c = c->a >> 7;", "ALR": "c->a &= v; c->c = c->a & 1; c->a >>= 1; NZ(c->a);", "ARR": "arr(c, v);",
    "SBX": "{ int t = (c->a & c->x) - v; c->c = t >= 0; c->x = t; NZ(c->x); }",
    "ANE": "c->a = (c->a | 0xEF) & c->x & v; NZ(c->a);", "LXA": "c->a = c->x = (c->a | 0xEE) & v; NZ(c->a);",
    "LAS": "c->a = c->x = c->s = v & c->s; NZ(c->a);",
}
STORE = {"STA": "c->a", "STX": "c->x", "STY": "c->y", "SAX": "c->a & c->x"}
MODIFY = {
    "ASL": "c->c = v >> 7; v <<= 1; NZ(v);", "LSR": "c->c = v & 1; v >>= 1; NZ(v);",
    "ROL": "{ u8 k = c->c; c->c = v >> 7; v = v << 1 | k; NZ(v); }", "ROR": "{ u8 k = c->c; c->c = v & 1; v = v >> 1 | k << 7; NZ(v); }",
    "INC": "v++; NZ(v);", "DEC": "v--; NZ(v);",
    "SLO": "c->c = v >> 7; v <<= 1; c->a |= v; NZ(c->a);", "RLA": "{ u8 k = c->c; c->c = v >> 7; v = v << 1 | k; c->a &= v; NZ(c->a); }",
    "SRE": "c->c = v & 1; v >>= 1; c->a ^= v; NZ(c->a);", "RRA": "{ u8 k = c->c; c->c = v & 1; v = v >> 1 | k << 7; adc(c, v); }",
    "DCP": "v--; CP(c->a, v);", "ISC": "v++; sbc(c, v);",
}
IMPLIED = {
    "CLC": "c->c = 0;", "SEC": "c->c = 1;", "CLD": "c->d = 0;", "SED": "c->d = 1;", "CLV": "c->v = 0;", "NOP": "",
    "TAX": "c->x = c->a; NZ(c->x);", "TAY": "c->y = c->a; NZ(c->y);", "TXA": "c->a = c->x; NZ(c->a);", "TYA": "c->a = c->y; NZ(c->a);",
    "TSX": "c->x = c->s; NZ(c->x);", "TXS": "c->s = c->x;", "INX": "c->x++; NZ(c->x);", "INY": "c->y++; NZ(c->y);",
    "DEX": "c->x--; NZ(c->x);", "DEY": "c->y--; NZ(c->y);",
}
BRANCH = {"BPL": "!c->n", "BMI": "c->n", "BVC": "!c->v", "BVS": "c->v", "BCC": "!c->c", "BCS": "c->c", "BNE": "!c->z", "BEQ": "c->z"}
HIGHSTORE = {"SHA": "c->a & c->x", "SHX": "c->x", "SHY": "c->y", "TAS": "c->a & c->x"}
ENDS = {"JMP", "RTS", "RTI", "BRK", "JAM"}      # danach geht es nicht mit dem naechsten Befehl weiter


class Fetched:
    """Operanden des Interpreters: erst zur Laufzeit bekannt."""
    literal = False
    pc = "c->pc"

    def lo(self) -> str: return "F()"
    def hi(self) -> str: return "F()"
    def jump(self, t: str) -> str: return f"c->pc = {t};"
    def done(self) -> str: return ""
    def leave(self) -> str: return ""


class Known:
    """Operanden eines uebersetzten Befehls: feste Zahlen oder (veraenderlich) aus dem RAM."""
    literal = True

    def __init__(self, addr: int, data: bytes, variable: set[int]):
        self.addr, self.data, self.variable = addr, data, variable
        self.next = addr + len(data) & 0xFFFF
        self.pc = f"{self.next:#x}"

    def fixed(self, i: int) -> bool: return self.addr + i not in self.variable
    def lo(self) -> str: return self._byte(1)
    def hi(self) -> str: return self._byte(2)
    def _byte(self, i: int) -> str: return f"(TA({self.addr + i:#x}), {self.data[i]:#x})" if self.fixed(i) else f"V({self.addr + i:#x})"

    def jump(self, t: str) -> str:
        return f"@{t}@" if t.startswith("0x") else f"c->pc = {t}; return;"

    def done(self) -> str: return f"NEXT({self.pc});"
    def leave(self) -> str: return f"c->pc = {self.pc}; return;"


def _address(x, mode: str, write: bool) -> list[str]:
    """Berechnet `ea` und verbraucht dabei die Takte vor dem eigentlichen Zugriff."""
    if x.literal and mode in ("zp", "abs"):
        n = 1 if mode == "zp" else 2
        if all(x.fixed(i) for i in range(1, n + 1)):
            return [f"TA({x.addr + i:#x});" for i in range(1, n + 1)] + [f"ea = {int.from_bytes(x.data[1:1 + n], 'little'):#x};"]
    if mode == "zp":
        return [f"ea = {x.lo()};"]
    if mode in ("zpx", "zpy"):
        return [f"ea = {x.lo()};", "RD(ea);", f"ea = (u8)(ea + c->{mode[2]});"]
    if mode == "abs":
        return [f"ea = {x.lo()};", f"ea |= {x.hi()} << 8;"]
    if mode in ("abx", "aby"):
        get = [f"ea = {x.lo()};", f"ea |= {x.hi()} << 8;"]
    elif mode == "iny":
        get = [f"lo = {x.lo()};", "ea = RD(lo);", "ea |= RD((u8)(lo + 1)) << 8;"]
    elif mode == "inx":
        return [f"lo = {x.lo()};", "RD(lo);", "lo += c->x;", "ea = RD(lo);", "ea |= RD((u8)(lo + 1)) << 8;"]
    else:
        raise ValueError(mode)
    r = "x" if mode == "abx" else "y"
    get += ["base = ea;", f"ea += c->{r};"]
    wrong = "RD((base & 0xFF00) | (ea & 0xFF));"      # Zugriff mit noch nicht berichtigtem High-Byte
    return get + ([wrong] if write else [f"if ((ea ^ base) & 0xFF00) {wrong}"])


def emit(op: int, x) -> list[str]:
    """C-Anweisungen fuer einen Befehl; der Takt fuer das Lesen des Opcodes ist schon vorbei."""
    name, mode = OPS[op]
    if name == "JAM":
        return ["jam(c);", "return;" if x.literal else ""]
    if mode == "acc":
        return ["T();", "v = c->a;", MODIFY[name], "c->a = v;", x.done()]
    if name in BRANCH:
        cond = BRANCH[name]
        if x.literal and x.fixed(1):
            t = x.next + ((x.data[1] ^ 0x80) - 0x80) & 0xFFFF
            if (t ^ x.next) & 0xFF00:
                return [f"TA({x.addr + 1:#x});", f"if ({cond}) {{ T(); T(); {x.jump(f'{t:#x}')} }}", x.done()]
            return [f"TA({x.addr + 1:#x});", f"if ({cond}) {{ T(); LATE({t:#x}); {x.jump(f'{t:#x}')} }}", x.done()]
        take = "if ((ea ^ base) & 0xFF00) T(); else LATE(ea); " + ("c->pc = ea; return;" if x.literal else "c->pc = ea;")
        return [f"lo = {x.lo()};", f"if ({cond}) {{ base = {x.pc}; ea = base + (i8)lo; T(); {take} }}", x.done()]
    if name == "JMP":
        if mode == "ind":
            return [f"ea = {x.lo()};", f"ea |= {x.hi()} << 8;", "v = RD(ea);", "lo = RD((ea & 0xFF00) | (u8)(ea + 1));", x.jump("lo << 8 | v")]
        if x.literal and x.fixed(1) and x.fixed(2):
            return [f"TA({x.addr + 1:#x}); TA({x.addr + 2:#x});", x.jump(f"{x.data[1] | x.data[2] << 8:#x}")]
        return [f"ea = {x.lo()};", f"ea |= {x.hi()} << 8;", x.jump("ea")]
    if name == "JSR":
        out = [f"ea = {x.lo()};", "T();"]
        ret = f"{x.addr + 2 & 0xFFFF:#x}" if x.literal else "c->pc"
        out += [f"PUSH({ret} >> 8);", f"PUSH({ret} & 0xFF);", f"ea |= {x.hi()} << 8;"]
        fixed = x.literal and x.fixed(1) and x.fixed(2)
        return out + [x.jump(f"{x.data[1] | x.data[2] << 8:#x}" if fixed else "ea")]
    if name == "RTS":
        return ["T(); T();", "ea = PULL();", "ea |= PULL() << 8;", "T();", x.jump("ea + 1")]
    if name == "RTI":
        return ["T(); T();", "set_p(c, PULL());", "ea = PULL();", "ea |= PULL() << 8;", x.jump("ea")]
    if name == "BRK":
        ret = f"{x.addr + 2 & 0xFFFF:#x}" if x.literal else "(u16)(c->pc + 1)"
        return ["T();", f"do_brk(c, {ret});", "return;" if x.literal else ""]
    if name == "PHA":
        return ["T();", "PUSH(c->a);", x.done()]
    if name == "PHP":
        return ["T();", "PUSH(get_p(c) | 0x30);", x.done()]
    if name == "PLA":
        return ["T(); T();", "c->a = PULL(); NZ(c->a);", x.done()]
    # Aenderungen am I-Bit wirken erst nach dem folgenden Befehl
    if name == "PLP":
        return ["T(); T();", "v = PULL(); HOLD(); set_p(c, v);", x.leave()]
    if name in ("CLI", "SEI"):
        return ["T();", f"HOLD(); c->i = {int(name == 'SEI')};", x.leave()]
    if name in IMPLIED and mode == "imp":
        return ["T();", IMPLIED[name], x.done()]
    if mode == "imm":
        return [f"v = {x.lo()};", READ[name], x.done()]
    if name in STORE:
        return [*_address(x, mode, True), f"WR(ea, {STORE[name]});", x.done()]
    if name in HIGHSTORE:
        out = _address(x, mode, True) + [f"v = {HIGHSTORE[name]};"]
        if name == "TAS":
            out.append("c->s = v;")
        return out + ["v &= (base >> 8) + 1;", "if ((ea ^ base) & 0xFF00) ea = (ea & 0xFF) | v << 8;", "WR(ea, v);", x.done()]
    if name in MODIFY:
        return [*_address(x, mode, True), "v = RD(ea);", "WR(ea, v);", MODIFY[name], "WR(ea, v);", x.done()]
    return [*_address(x, mode, False), "v = RD(ea);", READ[name], x.done()]


def cycles(op: int) -> int:
    """Takte ohne Seitenwechsel und ohne genommenen Sprung"""
    name, mode = OPS[op]
    if name in ("BRK",): return 7
    if name in ("JSR", "RTS", "RTI"): return 6
    if name == "JMP": return 5 if mode == "ind" else 3
    if name in ("PHA", "PHP"): return 3
    if name in ("PLA", "PLP"): return 4
    n = {"imp": 2, "acc": 2, "imm": 2, "rel": 2, "zp": 3, "zpx": 4, "zpy": 4, "abs": 4, "abx": 4, "aby": 4, "inx": 6, "iny": 5}[mode]
    if name in MODIFY and mode != "acc":
        return n + 2 + (mode in ("abx", "aby", "iny"))
    return n + (mode in ("abx", "aby", "iny") and (name in STORE or name in HIGHSTORE))


def interpreter_cases() -> str:
    """Rumpf des switch; wird fuer den C64 und fuer die 1541 eingebunden."""
    out = ["/* Automatisch erzeugt von c64decomp/mos.py */"]
    for op in range(256):
        out.append(f"case {op:#04x}: {{ {' '.join(s for s in emit(op, Fetched()) if s)} break; }} /* {' '.join(OPS[op])} */")
    return "\n".join(out) + "\n"


def cycle_table() -> str:
    return "static const u8 op_cycles[256] = {" + ",".join(str(cycles(i)) for i in range(256)) + "};\n"
