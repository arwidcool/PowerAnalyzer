//! A record of port 5026 with packed frames to a plain one: unpack <in> <out>
use std::io::{Read, Write};
fn main() {
    let a: Vec<String> = std::env::args().collect();
    let mut f = std::fs::File::open(&a[1]).unwrap();
    let mut w = std::io::BufWriter::new(std::fs::File::create_new(&a[2]).unwrap());
    let (mut u, mut b, mut o) = (pa_proto::unpack::Unpacker::default(), vec![0u8; 1 << 20], Vec::new());
    loop {
        let n = f.read(&mut b).unwrap();
        if n == 0 {
            break;
        }
        u.feed(&b[..n], &mut o);
        w.write_all(&o).unwrap();
        o.clear();
    }
}
