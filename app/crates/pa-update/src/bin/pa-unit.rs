//! `pa-unit`: the web app on a unit's SD card, from the command line.
//!   pa-unit version <host[:port]>          the unit's PA.VER version
//!   pa-unit push <host[:port]> <folder>    upload the web app in <folder> (a dist-sd or an install's webapp/)
use std::path::Path;
use std::process::ExitCode;

fn main() -> ExitCode {
    let a: Vec<String> = std::env::args().skip(1).collect();
    let r = match (a.first().map(String::as_str), a.get(1), a.get(2)) {
        (Some("version"), Some(h), _) => pa_update::unit::version(h).map(|v| match v {
            Some(v) => println!("{} ({} files)", v.version, v.files.len()),
            None => println!("no PA.VER on the card"),
        }),
        (Some("push"), Some(h), Some(dir)) => {
            let mut show = |stage: &str, file: &str, done: u64, total: u64| println!("{stage} {file} {done}/{total}");
            pa_update::unit::push(h, Path::new(dir), &mut show, &|| false).map(|v| println!("done: the unit has {}", v.version))
        }
        _ => Err("pa-unit version <host> | push <host> <folder>".into()),
    };
    match r {
        Ok(()) => ExitCode::SUCCESS,
        Err(e) => {
            eprintln!("{e}");
            ExitCode::FAILURE
        }
    }
}
