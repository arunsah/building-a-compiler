    ````markdown
Compare a shorter fence and a longer one that has trailing text.
```ava
a non-program with "unclosed strings
```
````` still part of the comment
    `````

fn main() -> i32 {
    let face = '\u{1F600}'
    let escaped = "a \"quote\" and {{literal braces}}"
    let raw = '''{"line": "a\nb"}'''
    let longer = """"one """ two """"" three""""
    let nested = """{render(Point { x = 42 }, "inner {1 + 2}" /* } */)}"""
    42
}
