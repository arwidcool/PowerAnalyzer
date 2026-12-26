//! RV32IMAC integer core, enough for src/loader and the V3F startup. One instruction = one cycle.
use crate::chip::Chip;

pub struct Cpu { pub x: [u32; 32], pub pc: u32, pub hart: u32, pub mtvec: u32, pub mepc: u32, pub mcause: u32 }

fn bits(v: u32, hi: u32, lo: u32) -> u32 { (v >> lo) & ((1 << (hi - lo + 1)) - 1) }
fn sx(v: u32, n: u32) -> u32 { (((v << (32 - n)) as i32) >> (32 - n)) as u32 }

/// 16-bit instruction to its 32-bit form (RVC, integer part). 0 = illegal.
fn expand(c: u32) -> u32 {
    let i = |imm: u32, rs1: u32, f3: u32, rd: u32, op: u32| (imm & 0xfff) << 20 | rs1 << 15 | f3 << 12 | rd << 7 | op;
    let r = |f7: u32, rs2: u32, rs1: u32, f3: u32, rd: u32| f7 << 25 | rs2 << 20 | rs1 << 15 | f3 << 12 | rd << 7 | 0x33;
    let s = |imm: u32, rs2: u32, rs1: u32| bits(imm, 11, 5) << 25 | rs2 << 20 | rs1 << 15 | 2 << 12 | bits(imm, 4, 0) << 7 | 0x23;
    let j = |o: u32, rd: u32| bits(o, 20, 20) << 31 | bits(o, 10, 1) << 21 | bits(o, 11, 11) << 20 | bits(o, 19, 12) << 12 | rd << 7 | 0x6f;
    let b = |o: u32, rs1: u32, f3: u32| bits(o, 12, 12) << 31 | bits(o, 10, 5) << 25 | rs1 << 15 | f3 << 12 | bits(o, 4, 1) << 8 | bits(o, 11, 11) << 7 | 0x63;
    let (rd, rs2, rdp, rs1p) = (bits(c, 11, 7), bits(c, 6, 2), bits(c, 4, 2) + 8, bits(c, 9, 7) + 8);
    let imm6 = sx(bits(c, 12, 12) << 5 | bits(c, 6, 2), 6);
    let wimm = bits(c, 5, 5) << 6 | bits(c, 12, 10) << 3 | bits(c, 6, 6) << 2;
    let jo = sx(bits(c, 12, 12) << 11 | bits(c, 8, 8) << 10 | bits(c, 10, 9) << 8 | bits(c, 6, 6) << 7 | bits(c, 7, 7) << 6
        | bits(c, 2, 2) << 5 | bits(c, 11, 11) << 4 | bits(c, 5, 3) << 1, 12);
    let bo = sx(bits(c, 12, 12) << 8 | bits(c, 6, 5) << 6 | bits(c, 2, 2) << 5 | bits(c, 11, 10) << 3 | bits(c, 4, 3) << 1, 9);
    match (c & 3, c >> 13 & 7) {
        (0, 0) if c != 0 => i(bits(c, 10, 7) << 6 | bits(c, 12, 11) << 4 | bits(c, 5, 5) << 3 | bits(c, 6, 6) << 2, 2, 0, rdp, 0x13),
        // WCH's own (XW): c.lbu, c.sb, c.lhu, c.sh and the stack forms, from the assembler's output
        (0, 1) | (0, 5) => {
            let o = bits(c, 12, 12) | bits(c, 6, 5) << 1 | bits(c, 11, 10) << 3;
            if c >> 15 == 0 { i(o, rs1p, 4, rdp, 0x03) } else { s(o, rdp, rs1p) & !(7 << 12) }
        }
        (2, 1) | (2, 5) => {
            let o = bits(c, 6, 5) << 1 | bits(c, 11, 10) << 3 | bits(c, 12, 12) << 5;
            if c >> 15 == 0 { i(o, rs1p, 5, rdp, 0x03) } else { s(o, rdp, rs1p) & !(7 << 12) | 1 << 12 }
        }
        (0, 4) if c >> 11 & 3 == 0 => {
            let (o1, o2) = (bits(c, 10, 7), bits(c, 10, 8) << 1 | bits(c, 7, 7) << 4);
            match bits(c, 6, 5) { 0 => i(o1, 2, 4, rdp, 0x03), 1 => i(o2, 2, 5, rdp, 0x03), 2 => s(o1, rdp, 2) & !(7 << 12), _ => s(o2, rdp, 2) & !(7 << 12) | 1 << 12 }
        }
        (0, 2) => i(wimm, rs1p, 2, rdp, 0x03),
        (0, 6) => s(wimm, rdp, rs1p),
        (1, 0) => i(imm6, rd, 0, rd, 0x13),
        (1, 1) => j(jo, 1),
        (1, 2) => i(imm6, 0, 0, rd, 0x13),
        (1, 3) if rd == 2 => i(sx(bits(c, 12, 12) << 9 | bits(c, 4, 3) << 7 | bits(c, 5, 5) << 6 | bits(c, 2, 2) << 5 | bits(c, 6, 6) << 4, 10), 2, 0, 2, 0x13),
        (1, 3) => imm6 << 12 | rd << 7 | 0x37,
        (1, 4) => match bits(c, 11, 10) {
            0 => i(bits(c, 6, 2), rs1p, 5, rs1p, 0x13),
            1 => i(bits(c, 6, 2) | 0x400, rs1p, 5, rs1p, 0x13),
            2 => i(imm6, rs1p, 7, rs1p, 0x13),
            _ => match bits(c, 6, 5) { 0 => r(0x20, rdp, rs1p, 0, rs1p), 1 => r(0, rdp, rs1p, 4, rs1p), 2 => r(0, rdp, rs1p, 6, rs1p), _ => r(0, rdp, rs1p, 7, rs1p) },
        },
        (1, 5) => j(jo, 0),
        (1, 6) => b(bo, rs1p, 0),
        (1, 7) => b(bo, rs1p, 1),
        (2, 0) => i(bits(c, 6, 2), rd, 1, rd, 0x13),
        (2, 2) => i(bits(c, 3, 2) << 6 | bits(c, 12, 12) << 5 | bits(c, 6, 4) << 2, 2, 2, rd, 0x03),
        (2, 4) => match (bits(c, 12, 12), rs2) {
            (0, 0) => i(0, rd, 0, 0, 0x67), (0, _) => r(0, rs2, 0, 0, rd),
            (1, 0) => i(0, rd, 0, 1, 0x67), (_, _) => r(0, rs2, rd, 0, rd),
        },
        (2, 6) => s(bits(c, 8, 7) << 6 | bits(c, 12, 9) << 2, rs2, 2),
        _ => 0,
    }
}

impl Cpu {
    pub fn new(hart: u32, pc: u32) -> Cpu { Cpu { x: [0; 32], pc, hart, mtvec: 0, mepc: 0, mcause: 0 } }

    pub fn step(&mut self, m: &mut Chip) -> Result<(), String> {
        if m.hung { return Ok(()); } // the bus never answered: only a reset helps
        let at = self.pc;
        self.one(m)?;
        if m.trap { m.trap = false; self.mepc = at; self.mcause = 7; self.pc = self.mtvec & !3; }
        Ok(())
    }
    fn one(&mut self, m: &mut Chip) -> Result<(), String> {
        let half = m.fetch(self.pc)?;
        let (i, len) = if half & 3 == 3 { (half | m.fetch(self.pc + 2)? << 16, 4) } else { (expand(half), 2) };
        let pc = self.pc;
        let bad = || Err(format!("illegal instruction {:08x} at {:08x}", i, pc));
        let (rd, f3, rs1, rs2, f7) = (bits(i, 11, 7) as usize, bits(i, 14, 12), bits(i, 19, 15) as usize, bits(i, 24, 20) as usize, i >> 25);
        let (a, b, ii) = (self.x[rs1], self.x[rs2], ((i as i32) >> 20) as u32);
        let mut next = pc.wrapping_add(len);
        let mut v = None;
        match i & 0x7f {
            0x37 => v = Some(i & 0xffff_f000),
            0x17 => v = Some(pc.wrapping_add(i & 0xffff_f000)),
            0x6f => { v = Some(next); next = pc.wrapping_add(sx(bits(i, 31, 31) << 20 | bits(i, 19, 12) << 12 | bits(i, 20, 20) << 11 | bits(i, 30, 21) << 1, 21)); }
            0x67 => { v = Some(next); next = a.wrapping_add(ii) & !1; }
            0x63 => {
                let t = match f3 { 0 => a == b, 1 => a != b, 4 => (a as i32) < b as i32, 5 => a as i32 >= b as i32, 6 => a < b, 7 => a >= b, _ => return bad() };
                if t { next = pc.wrapping_add(sx(bits(i, 31, 31) << 12 | bits(i, 7, 7) << 11 | bits(i, 30, 25) << 5 | bits(i, 11, 8) << 1, 13)); }
            }
            0x03 => {
                let ad = a.wrapping_add(ii);
                v = Some(match f3 { 0 => sx(m.load(ad, 1)?, 8), 1 => sx(m.load(ad, 2)?, 16), 2 => m.load(ad, 4)?, 4 => m.load(ad, 1)?, 5 => m.load(ad, 2)?, _ => return bad() });
            }
            0x23 => {
                let ad = a.wrapping_add(sx(f7 << 5 | bits(i, 11, 7), 12));
                match f3 { 0 => m.store(ad, b & 0xff, 1)?, 1 => m.store(ad, b & 0xffff, 2)?, 2 => m.store(ad, b, 4)?, _ => return bad() }
            }
            0x13 => v = Some(match (f3, f7) {
                (0, _) => a.wrapping_add(ii), (2, _) => ((a as i32) < ii as i32) as u32, (3, _) => (a < ii) as u32,
                (4, _) => a ^ ii, (6, _) => a | ii, (7, _) => a & ii,
                (1, 0) => a << rs2, (5, 0) => a >> rs2, (5, 0x20) => (a as i32 >> rs2) as u32, _ => return bad(),
            }),
            0x33 => v = Some(match (f7, f3) {
                (0, 0) => a.wrapping_add(b), (0x20, 0) => a.wrapping_sub(b), (0, 1) => a << (b & 31), (0, 2) => ((a as i32) < b as i32) as u32,
                (0, 3) => (a < b) as u32, (0, 4) => a ^ b, (0, 5) => a >> (b & 31), (0x20, 5) => (a as i32 >> (b & 31)) as u32, (0, 6) => a | b, (0, 7) => a & b,
                (1, 0) => a.wrapping_mul(b), (1, 3) => ((a as u64 * b as u64) >> 32) as u32, (1, 5) if b != 0 => a / b, (1, 7) if b != 0 => a % b,
                _ => return bad(),
            }),
            0x0f => {}
            0x73 if f3 == 0 => { if i != 0x3020_0073 { return bad(); } next = self.mepc; }
            0x73 => {
                let csr = i >> 20;
                let old = match csr { 0xF14 => self.hart, 0x305 => self.mtvec, 0x341 => self.mepc, 0x342 => self.mcause, _ => 0 };
                if f3 & 3 == 1 {
                    let w = if f3 & 4 != 0 { rs1 as u32 } else { a };
                    match csr { 0x305 => self.mtvec = w, 0x341 => self.mepc = w, _ => {} }
                }
                v = Some(old);
            }
            _ => return bad(),
        }
        if let (Some(v), true) = (v, rd != 0) { self.x[rd] = v; }
        self.pc = next;
        Ok(())
    }
}
