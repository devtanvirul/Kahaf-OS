//! For the tests: one question on standard input, its answer on standard output.
use std::io::{Read, Write};

fn main() {
    let mut question = String::new();
    std::io::stdin().read_to_string(&mut question).expect("text");
    let answer = kahaf::answer(&question).unwrap_or_default().join("\0");
    std::io::stdout().write_all(answer.as_bytes()).expect("output");
}
