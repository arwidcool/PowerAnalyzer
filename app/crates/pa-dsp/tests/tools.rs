//! The bench tools in examples/: the help line of each names itself, and none reads from a folder of one PC.
#[test]
fn the_tools_say_their_own_name_and_hold_no_path() {
    let dir = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("examples");
    let all: Vec<(String, String)> = std::fs::read_dir(dir).unwrap().flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "rs"))
        .map(|p| (p.file_stem().unwrap().to_string_lossy().into_owned(), std::fs::read_to_string(&p).unwrap())).collect();
    let mut bad = vec![];
    for (name, text) in &all {
        let help: String = text.lines().filter(|l| l.starts_with("//!")).collect();
        for (other, _) in all.iter().filter(|o| o.0 != *name && o.0.len() > 4) {
            if help.contains(&format!("{other} <")) && !help.contains(name.as_str()) {
                bad.push(format!("{name}: the help line is that of {other}"));
            }
        }
        if [":/", ":\\\\"].iter().any(|d| text.match_indices(d).any(|(i, _)| i > 1 && text.as_bytes()[i - 1].is_ascii_uppercase() && text.as_bytes()[i - 2] == b'"')) {
            bad.push(format!("{name}: a folder of one PC"));
        }
    }
    assert!(bad.is_empty(), "{}", bad.join("\n"));
}
