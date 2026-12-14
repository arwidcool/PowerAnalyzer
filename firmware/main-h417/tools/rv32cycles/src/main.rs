//! rv32cycles - runs a bare-metal RV32IM + Zba/Zbb/Zbs ELF (tools/rv32cycles/bench) and counts instructions and
//! cycles of the V3F core under two cost models. OPT-V3F display benchmark (reports/OPT-V3F-display-report.md).
//!
//! ecall a7 = 1: exit(a0). a7 = 2: mark(a0 = id, a1 = value): prints "MARK id value instret cyc_lo cyc_hi".
//! a7 = 3: print the NUL-terminated string at a0. CSR cycle (0xC00) reads the conservative cycle count.
//! Usage: rv32cycles BENCH.elf FONTS.BIN    (RV32_PROFILE=file: instructions per pc, for tools/rv32cycles/prof.py)
use std::env;
use std::fs;

const MEM_BASE: u32 = 0x2010_0000;
const MEM_SIZE: usize = 0x10_0000; // 1 MB
const FONT_ADDR: u32 = 0x201E_0000;

// Cost models. "lo": 1 per instruction, taken branch or jump +1, mul 1, div 17.
// "hi": load 2, taken branch / jal / jalr 3, mul 2, div 35, everything else 1. QingKe V3F: 3-stage, single issue,
// prefetch on (CSR 0xBC0 pipe_acc 01), zero-wait shared SRAM (RM 1.2.1, 4.1). Timings beyond that are not published.
struct Cpu {
    x: [u32; 32],
    pc: u32,
    mem: Vec<u8>,
    instret: u64,
    lo: u64,
    hi: u64,
    prof: Option<std::collections::HashMap<u32, u64>>,
}

impl Cpu {
    fn idx(&self, a: u32, n: usize) -> usize {
        let o = a.wrapping_sub(MEM_BASE) as usize;
        if o + n > MEM_SIZE {
            panic!("memory access 0x{:08x} out of range at pc 0x{:08x}", a, self.pc);
        }
        o
    }
    fn r8(&self, a: u32) -> u32 { self.mem[self.idx(a, 1)] as u32 }
    fn r16(&self, a: u32) -> u32 { let o = self.idx(a, 2); u16::from_le_bytes([self.mem[o], self.mem[o + 1]]) as u32 }
    fn r32(&self, a: u32) -> u32 {
        let o = self.idx(a, 4);
        u32::from_le_bytes([self.mem[o], self.mem[o + 1], self.mem[o + 2], self.mem[o + 3]])
    }
    fn w8(&mut self, a: u32, v: u32) { let o = self.idx(a, 1); self.mem[o] = v as u8; }
    fn w16(&mut self, a: u32, v: u32) { let o = self.idx(a, 2); self.mem[o..o + 2].copy_from_slice(&(v as u16).to_le_bytes()); }
    fn w32(&mut self, a: u32, v: u32) { let o = self.idx(a, 4); self.mem[o..o + 4].copy_from_slice(&v.to_le_bytes()); }
    fn cost(&mut self, lo: u64, hi: u64) { self.lo += lo; self.hi += hi; }
    fn cstr(&self, a: u32) -> String {
        let mut s = String::new();
        let mut p = a;
        loop { let c = self.r8(p); if c == 0 { break; } s.push(c as u8 as char); p += 1; }
        s
    }

    /// One instruction. Returns Some(code) on exit.
    fn step(&mut self) -> Option<i32> {
        let i = self.r32(self.pc);
        if i & 3 != 3 { panic!("compressed instruction at 0x{:08x}: build the bench without C", self.pc); }
        let op = i & 0x7f;
        let rd = ((i >> 7) & 31) as usize;
        let f3 = (i >> 12) & 7;
        let rs1 = ((i >> 15) & 31) as usize;
        let rs2 = ((i >> 20) & 31) as usize;
        let f7 = i >> 25;
        let a = self.x[rs1];
        let b = self.x[rs2];
        let imm_i = ((i as i32) >> 20) as u32;
        let imm_s = ((((i as i32) >> 25) << 5) as u32) | ((i >> 7) & 31);
        let imm_b = ((((i as i32) >> 31) << 12) as u32) | (((i >> 7) & 1) << 11) | (((i >> 25) & 0x3f) << 5) | (((i >> 8) & 15) << 1);
        let imm_u = i & 0xffff_f000;
        let imm_j = ((((i as i32) >> 31) << 20) as u32) | (i & 0xff000) | (((i >> 20) & 1) << 11) | (((i >> 21) & 0x3ff) << 1);
        let mut next = self.pc.wrapping_add(4);
        let mut v: Option<u32> = None;
        self.instret += 1;
        if let Some(p) = self.prof.as_mut() { *p.entry(self.pc).or_insert(0) += 1; }
        match op {
            0x37 => { v = Some(imm_u); self.cost(1, 1); }
            0x17 => { v = Some(self.pc.wrapping_add(imm_u)); self.cost(1, 1); }
            0x6f => { v = Some(next); next = self.pc.wrapping_add(imm_j); self.cost(2, 3); }
            0x67 => { v = Some(next); next = a.wrapping_add(imm_i) & !1; self.cost(2, 3); }
            0x63 => {
                let t = match f3 {
                    0 => a == b, 1 => a != b, 4 => (a as i32) < (b as i32), 5 => (a as i32) >= (b as i32),
                    6 => a < b, 7 => a >= b, _ => panic!("bad branch"),
                };
                if t { next = self.pc.wrapping_add(imm_b); self.cost(2, 3); } else { self.cost(1, 1); }
            }
            0x03 => {
                let ad = a.wrapping_add(imm_i);
                v = Some(match f3 {
                    0 => self.r8(ad) as i8 as i32 as u32, 1 => self.r16(ad) as i16 as i32 as u32, 2 => self.r32(ad),
                    4 => self.r8(ad), 5 => self.r16(ad), _ => panic!("bad load"),
                });
                self.cost(1, 2);
            }
            0x23 => {
                let ad = a.wrapping_add(imm_s);
                match f3 { 0 => self.w8(ad, b), 1 => self.w16(ad, b), 2 => self.w32(ad, b), _ => panic!("bad store") }
                self.cost(1, 1);
            }
            0x13 => {
                let sh = (imm_i & 31) as u32;
                let f6 = i >> 26;
                v = Some(match f3 {
                    0 => a.wrapping_add(imm_i),
                    2 => ((a as i32) < (imm_i as i32)) as u32,
                    3 => (a < imm_i) as u32,
                    4 => a ^ imm_i, 6 => a | imm_i, 7 => a & imm_i,
                    1 => match i >> 20 {
                        x if x >> 5 == 0 => a << sh,
                        0x600 => a.leading_zeros(), 0x601 => a.trailing_zeros(), 0x602 => a.count_ones(),
                        0x604 => a as u8 as i8 as i32 as u32, 0x605 => a as u16 as i16 as i32 as u32,
                        x if x >> 5 == 0x14 => a | (1 << sh),   // bseti
                        x if x >> 5 == 0x24 => a & !(1 << sh),  // bclri
                        x if x >> 5 == 0x34 => a ^ (1 << sh),   // binvi
                        _ => panic!("op-imm f3 1 0x{:08x} at 0x{:08x}", i, self.pc),
                    },
                    5 => match (f6, i >> 20) {
                        (0, _) => a >> sh,
                        (0x10, _) => ((a as i32) >> sh) as u32,
                        (_, 0x287) => { let mut r = 0u32; for k in 0..4 { if (a >> (8 * k)) & 0xff != 0 { r |= 0xff << (8 * k); } } r }
                        (_, 0x698) => a.swap_bytes(),
                        (0x18, _) => a.rotate_right(sh),
                        (0x12, _) => (a >> sh) & 1, // bexti
                        _ => panic!("op-imm f3 5 0x{:08x} at 0x{:08x}", i, self.pc),
                    },
                    _ => unreachable!(),
                });
                self.cost(1, 1);
            }
            0x33 => {
                let (r, lo, hi) = match (f7, f3) {
                    (0, 0) => (a.wrapping_add(b), 1, 1), (0x20, 0) => (a.wrapping_sub(b), 1, 1),
                    (0, 1) => (a << (b & 31), 1, 1), (0, 2) => (((a as i32) < (b as i32)) as u32, 1, 1),
                    (0, 3) => ((a < b) as u32, 1, 1), (0, 4) => (a ^ b, 1, 1), (0, 5) => (a >> (b & 31), 1, 1),
                    (0x20, 5) => (((a as i32) >> (b & 31)) as u32, 1, 1), (0, 6) => (a | b, 1, 1), (0, 7) => (a & b, 1, 1),
                    (1, 0) => (a.wrapping_mul(b), 1, 2),
                    (1, 1) => ((((a as i32 as i64) * (b as i32 as i64)) >> 32) as u32, 1, 2),
                    (1, 2) => ((((a as i32 as i64) * (b as u64 as i64)) >> 32) as u32, 1, 2),
                    (1, 3) => ((((a as u64) * (b as u64)) >> 32) as u32, 1, 2),
                    (1, 4) => (if b == 0 { u32::MAX } else if a == 0x8000_0000 && b == u32::MAX { a } else { ((a as i32) / (b as i32)) as u32 }, 17, 35),
                    (1, 5) => (if b == 0 { u32::MAX } else { a / b }, 17, 35),
                    (1, 6) => (if b == 0 { a } else if a == 0x8000_0000 && b == u32::MAX { 0 } else { ((a as i32) % (b as i32)) as u32 }, 17, 35),
                    (1, 7) => (if b == 0 { a } else { a % b }, 17, 35),
                    (0x10, 2) => ((a << 1).wrapping_add(b), 1, 1), (0x10, 4) => ((a << 2).wrapping_add(b), 1, 1),
                    (0x10, 6) => ((a << 3).wrapping_add(b), 1, 1),
                    (0x20, 7) => (a & !b, 1, 1), (0x20, 6) => (a | !b, 1, 1), (0x20, 4) => (!(a ^ b), 1, 1),
                    (5, 4) => (if (a as i32) < (b as i32) { a } else { b }, 1, 1), (5, 5) => (a.min(b), 1, 1),
                    (5, 6) => (if (a as i32) > (b as i32) { a } else { b }, 1, 1), (5, 7) => (a.max(b), 1, 1),
                    (4, 4) if rs2 == 0 => (a & 0xffff, 1, 1), // zext.h
                    (0x30, 1) => (a.rotate_left(b & 31), 1, 1), (0x30, 5) => (a.rotate_right(b & 31), 1, 1),
                    (0x14, 1) => (a | (1 << (b & 31)), 1, 1), (0x24, 1) => (a & !(1 << (b & 31)), 1, 1),
                    (0x34, 1) => (a ^ (1 << (b & 31)), 1, 1), (0x24, 5) => ((a >> (b & 31)) & 1, 1, 1),
                    _ => panic!("op 0x{:08x} at 0x{:08x}", i, self.pc),
                };
                v = Some(r);
                self.cost(lo, hi);
            }
            0x0f => { self.cost(1, 1); } // fence
            0x73 => {
                self.cost(1, 1);
                if i == 0x0000_0073 {
                    match self.x[17] {
                        1 => return Some(self.x[10] as i32),
                        2 => println!("MARK {} {} {} {} {}", self.x[10], self.x[11], self.instret, self.lo, self.hi),
                        3 => print!("{}", self.cstr(self.x[10])),
                        n => panic!("ecall {}", n),
                    }
                } else if f3 != 0 {
                    let csr = i >> 20;
                    v = Some(match csr { 0xC00 | 0xB00 => self.hi as u32, 0xC02 | 0xB02 => self.instret as u32, _ => 0 });
                } else {
                    panic!("system 0x{:08x}", i);
                }
            }
            _ => panic!("opcode 0x{:08x} at 0x{:08x}", i, self.pc),
        }
        if let Some(val) = v { if rd != 0 { self.x[rd] = val; } }
        self.pc = next;
        None
    }
}

fn u16le(d: &[u8], o: usize) -> u32 { u16::from_le_bytes([d[o], d[o + 1]]) as u32 }
fn u32le(d: &[u8], o: usize) -> u32 { u32::from_le_bytes([d[o], d[o + 1], d[o + 2], d[o + 3]]) }

fn main() {
    let args: Vec<String> = env::args().collect();
    if args.len() < 3 { eprintln!("usage: rv32cycles BENCH.elf FONTS.BIN"); std::process::exit(2); }
    let elf = fs::read(&args[1]).expect("elf");
    let fonts = fs::read(&args[2]).expect("fonts");
    let mut cpu = Cpu { x: [0; 32], pc: u32le(&elf, 24), mem: vec![0; MEM_SIZE], instret: 0, lo: 0, hi: 0,
        prof: env::var("RV32_PROFILE").ok().map(|_| std::collections::HashMap::new()) };
    let (phoff, phnum, phsz) = (u32le(&elf, 28) as usize, u16le(&elf, 44) as usize, u16le(&elf, 42) as usize);
    for k in 0..phnum {
        let p = phoff + k * phsz;
        if u32le(&elf, p) != 1 { continue; }
        let (off, vaddr, filesz) = (u32le(&elf, p + 4) as usize, u32le(&elf, p + 8), u32le(&elf, p + 16) as usize);
        let o = cpu.idx(vaddr, filesz.max(1));
        cpu.mem[o..o + filesz].copy_from_slice(&elf[off..off + filesz]);
    }
    let o = cpu.idx(FONT_ADDR, fonts.len());
    cpu.mem[o..o + fonts.len()].copy_from_slice(&fonts);
    cpu.x[2] = MEM_BASE + MEM_SIZE as u32 - 16;
    cpu.x[10] = FONT_ADDR;
    cpu.x[11] = fonts.len() as u32;
    loop {
        if let Some(code) = cpu.step() {
            println!("EXIT {} instret {} cycles_lo {} cycles_hi {}", code, cpu.instret, cpu.lo, cpu.hi);
            if let (Some(p), Ok(f)) = (cpu.prof.as_ref(), env::var("RV32_PROFILE")) {
                let mut v: Vec<_> = p.iter().collect();
                v.sort();
                let s: String = v.iter().map(|(a, n)| format!("{:08x} {}\n", a, n)).collect();
                fs::write(f, s).expect("profile");
            }
            std::process::exit(code);
        }
    }
}
